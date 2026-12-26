// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The icon of "Open in Terminal" (docs/fidelity/terminal-icon.md): one drawing of our own, the same in every menu that offers the command and in
// both icon themes. The menus are the real ones, opened; what is compared is the picture on the screen against the SVG file of the repository,
// rendered here at the device size (never through the icon engine).
#include "application.h"
#include "explorercomputerpage.h"
#include "explorercontextmenu.h"
#include "explorericons.h"
#include "explorernavmenu.h"
#include "mainwindow.h"
#include "settings.h"
#include "synthetic_windows_set.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QAbstractItemView>
#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPainter>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cmath>
#include <functional>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
Application* g_app = nullptr;
const QString kLabel = u"Abrir no Terminal"_s;

QPalette palette(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
    p.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(28, 28, 28) : QColor(Qt::white));
    p.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
    return p;
}
double luminance(const QColor& c) {
    const auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c.redF()) + 0.7152 * f(c.greenF()) + 0.0722 * f(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}
// The file the repository ships for a device size: the variant drawn for exactly that size, else the scalable one.
QString sourceFile(int side) {
    const QString dir = QStringLiteral(CLEAN_SVG_DIR);
    const QString sized = dir + u"/terminal@%1.svg"_s.arg(side);
    return QFile::exists(sized) ? sized : dir + u"/terminal.svg"_s;
}
QImage sourceArt(int side) {
    QSvgRenderer renderer(sourceFile(side));
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if(!renderer.isValid()) return {};
    QPainter painter(&image);
    renderer.render(&painter, QRectF(0, 0, side, side));
    painter.end();
    return image;
}
QImage over(const QImage& art, const QColor& surface) {
    QImage image(art.size(), QImage::Format_RGB32);
    image.fill(surface);
    QPainter painter(&image);
    painter.drawImage(0, 0, art);
    painter.end();
    return image;
}
int worstDifference(const QImage& shot, const QPoint& at, const QImage& expected) {
    int worst = 0;
    for(int y = 0; y < expected.height(); ++y)
        for(int x = 0; x < expected.width(); ++x) {
            const QColor a = shot.pixelColor(at.x() + x, at.y() + y), b = expected.pixelColor(x, y);
            worst = qMax(worst, qMax(qAbs(a.red() - b.red()), qMax(qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue()))));
        }
    return worst;
}
class FakeSource final : public ExplorerComputerSource {
public:
    QList<ExplorerDriveEntry> list;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString&) override {}
};
}   // namespace

class TerminalIconTest : public QObject {
    Q_OBJECT

    // Empty when the row of `menu` shows the SVG; otherwise what is wrong. `shot` receives the picture of the icon as it is on the screen.
    static QString checkRow(QMenu* menu, const QString& tag, QImage* icon = nullptr, QColor* surfaceOut = nullptr) {
        QAction* row = nullptr;
        for(QAction* a : menu->actions()) if(a->isVisible() && a->text().remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0) == kLabel) row = a;
        if(!row) return tag + u": no Terminal row"_s;
        if(row->icon().isNull()) return tag + u": the Terminal row has no icon"_s;
        const qreal dpr = menu->devicePixelRatioF();
        QImage shot = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
        shot.setDevicePixelRatio(1);
        if(qEnvironmentVariableIsSet("TERMINAL_SHOT_DIR"))
            shot.save(u"%1/%2-dpr%3.png"_s.arg(qEnvironmentVariable("TERMINAL_SHOT_DIR"), QString(tag).replace(QLatin1Char(' '), QLatin1Char('_'))).arg(dpr));
        const QRect r = menu->actionGeometry(row);
        const int side = qRound(16 * dpr);
        const QColor surface = shot.pixelColor(qRound(6 * dpr), qRound(r.center().y() * dpr));
        const QImage expected = over(sourceArt(side), surface);
        int best = 256;
        QPoint where;
        for(int y = qRound(r.top() * dpr); y + side <= qRound((r.bottom() + 1) * dpr); ++y)
            for(int x = 0; x <= qRound(24 * dpr); ++x)
                if(const int d = worstDifference(shot, QPoint(x, y), expected); d < best) { best = d; where = QPoint(x, y); }
        if(icon) *icon = shot.copy(QRect(where, QSize(side, side)));
        if(surfaceOut) *surfaceOut = surface;
        if(best > 2) return tag + u": the icon on the screen is not %1 (worst channel difference %2)"_s.arg(QFileInfo(sourceFile(side)).fileName()).arg(best);
        const double off = std::abs(where.y() + side / 2.0 - (r.top() + r.height() / 2.0) * dpr);
        if(off > dpr) return tag + u": the icon is %1 device px off the middle of its row"_s.arg(off);
        return {};
    }
    static QModelIndex childIndex(TabPage* page, const QString& name) {
        const auto* model = page->folderView()->model();
        for(int i = 0; i < model->rowCount(); ++i) if(model->index(i, 0).data().toString() == name) return model->index(i, 0);
        return {};
    }
    // A real right click on the items `names` (none = the background); `inspect` runs while the menu is open.
    static bool rightClick(MainWindow& w, const QStringList& names, const std::function<void(QMenu*)>& inspect) {
        auto* page = w.currentPage();
        auto* fv = page->folderView();
        auto* cv = fv->childView();
        for(const QString& n : names) if(!QTest::qWaitFor([&] { return childIndex(page, n).isValid(); }, 5000)) return false;
        if(!QTest::qWaitFor([&] { return bool(fv->folderInfo()); }, 5000)) return false;
        cv->clearSelection();
        QPoint vp(cv->viewport()->width() - 6, cv->viewport()->height() - 6);
        for(int i = 0; i < names.size(); ++i) {
            const QModelIndex idx = childIndex(page, names.at(i));
            if(i == 0) { cv->setCurrentIndex(idx); vp = cv->visualRect(idx).center(); }
            else cv->selectionModel()->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        bool got = false;
        QTimer poll, guard;
        poll.setInterval(10);
        connect(&poll, &QTimer::timeout, &poll, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !m->isVisible()) return;
            poll.stop();
            got = true;
            inspect(m);
            if(m->isVisible()) m->close();
        });
        guard.setSingleShot(true);
        connect(&guard, &QTimer::timeout, &guard, [] { if(auto* m = QApplication::activePopupWidget()) m->close(); });
        guard.start(8000);
        poll.start();
        const QPoint pos = cv->viewport()->mapTo(fv, vp);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
        QApplication::sendEvent(fv, &ev);
        return got;
    }
    static void themes() {
        QTest::addColumn<bool>("windows");
        QTest::addColumn<bool>("dark");
        for(const bool windows : {false, true})
            for(const bool dark : {false, true}) QTest::addRow("%s %s", windows ? "windows" : "fluent", dark ? "dark" : "light") << windows << dark;
    }
    void apply(bool windows, bool dark) {
        QApplication::setPalette(palette(dark));
        if(windows) {
            set_ = std::make_unique<SyntheticWindows::Set>();
            QVERIFY(set_->ok());
            QVERIFY(WindowsIcons::load(nullptr, false));
        }
        g_app->setWindowsIconTheme(windows);
        QCOMPARE(ExplorerIcons::windowsSetActive(), windows);
    }
    std::unique_ptr<SyntheticWindows::Set> set_;

private Q_SLOTS:
    void init() {
        g_app->settings().load(u"terminal-icon"_s);
        g_app->settings().setTerminal(u"xterm"_s);
    }
    void cleanup() {
        g_app->settings().setClassicContextMenu(false);
        g_app->setWindowsIconTheme(false);
        set_.reset();
        QApplication::setPalette(palette(false));
    }

    void theRoleIsTheSameDrawingInBothThemes_data() { themes(); }
    void theRoleIsTheSameDrawingInBothThemes() {
        QFETCH(bool, windows);
        QFETCH(bool, dark);
        apply(windows, dark);
        const QIcon icon = ExplorerIcons::icon(u"terminal"_s);
        QVERIFY2(!icon.isNull(), "this theme has no icon for the role `terminal`");
        for(const int side : {16, 20, 24, 32, 40, 48, 64}) {
            const QImage got = icon.pixmap(QSize(side, side), 1.0).toImage(), expected = sourceArt(side);
            QVERIFY(!expected.isNull());
            const int worst = worstDifference(over(got, Qt::black), {}, over(expected, Qt::black));
            QVERIFY2(worst <= 1, qPrintable(u"%1 px: not %2 (difference %3)"_s.arg(side).arg(QFileInfo(sourceFile(side)).fileName()).arg(worst)));
        }
    }
    // The roles shared by both themes are these: Fluent has no glyph for any of them. Every other redrawn role still belongs to the Windows theme alone.
    void fluentTakesNoOtherRedrawnRole() {
        QStringList shared;
        QFile names(u":/icons/redrawn-names.json"_s);
        QVERIFY(names.open(QIODevice::ReadOnly));
        const QJsonObject all = QJsonDocument::fromJson(names.readAll()).object();
        QVERIFY(all.size() > 200);
        for(auto it = all.begin(); it != all.end(); ++it) if(ExplorerIcons::hasRedrawnArt(it.key())) shared << it.key();
        shared.sort();
        QCOMPARE(shared, (QStringList{u"eject"_s, u"extract-all"_s, u"mount-image"_s, u"recycle-empty"_s, u"recycle-restore-all"_s, u"recycle-restore-selected"_s, u"rotate-left"_s,
                                      u"rotate-right"_s, u"set-as-wallpaper"_s, u"terminal"_s}));
    }

    void everyMenuShowsTheDrawing_data() { themes(); }
    void everyMenuShowsTheDrawing() {
        QFETCH(bool, windows);
        QFETCH(bool, dark);
        apply(windows, dark);
        const QString theme = QString::fromLatin1(QTest::currentDataTag());
        QStringList problems;
        const auto check = [&](QMenu* m, const QString& tag) { if(const QString p = checkRow(m, theme + QLatin1Char(' ') + tag); !p.isEmpty()) problems << p; };
        QTemporaryDir root(QDir::tempPath() + u"/ti-XXXXXX"_s);
        QVERIFY(root.isValid() && QDir(root.path()).mkdir(u"Pasta"_s));
        { QFile f(root.filePath(u"a.txt"_s)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        for(const bool classic : {true, false}) {
            g_app->settings().setClassicContextMenu(classic);
            const QString kind = classic ? u"classic "_s : u"modern "_s;
            MainWindow w(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QVERIFY(rightClick(w, {u"Pasta"_s}, [&](QMenu* m) { check(m, kind + u"folder"_s); }));
            QVERIFY(rightClick(w, {}, [&](QMenu* m) { check(m, kind + u"background"_s); }));
            if(classic) QVERIFY(rightClick(w, {u"Pasta"_s, u"a.txt"_s}, [&](QMenu* m) { check(m, kind + u"folder and file"_s); }));
        }
        ExplorerNavMenu::Context ctx;
        ctx.kind = ExplorerNavMenu::Kind::TreeFolder;
        ctx.native = ctx.terminalConfigured = true;
        ExplorerNavMenu::Hooks hooks;
        hooks.run = [](ExplorerNavMenu::Cmd) {};
        std::unique_ptr<QMenu> nav(ExplorerNavMenu::buildMenu(ctx, hooks, nullptr));
        nav->popup(QPoint(20, 20));
        check(nav.get(), u"navigation pane"_s);
        nav->close();
        auto* source = new FakeSource;
        ExplorerDriveEntry e;
        e.id = u"d"_s; e.name = u"Dados"_s; e.uri = u"file:///tmp"_s; e.mounted = true;
        source->list = {e};
        ExplorerComputerPage page(source);
        source->setParent(&page);
        page.openTerminal = [](const QString&) {};
        page.resize(900, 500);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        std::unique_ptr<QMenu> drive(page.buildContextMenu(u"d"_s, true, true));   // Shift: the classic list with the Terminal row
        QVERIFY(drive);
        drive->popup(QPoint(20, 20));
        check(drive.get(), u"This PC"_s);
        drive->close();
        QVERIFY2(problems.isEmpty(), qPrintable(u"\n  "_s + problems.join(u"\n  "_s)));
    }

    // Measured on the open menu: the title band is what stands out from the menu, the prompt what stands out from the window.
    void theDrawingIsLegibleOnBothMenus_data() { themes(); }
    void theDrawingIsLegibleOnBothMenus() {
        QFETCH(bool, windows);
        QFETCH(bool, dark);
        apply(windows, dark);
        ExplorerNavMenu::Context ctx;
        ctx.kind = ExplorerNavMenu::Kind::TreeFolder;
        ctx.native = ctx.terminalConfigured = true;
        ExplorerNavMenu::Hooks hooks;
        hooks.run = [](ExplorerNavMenu::Cmd) {};
        std::unique_ptr<QMenu> m(ExplorerNavMenu::buildMenu(ctx, hooks, nullptr));
        m->popup(QPoint(20, 20));
        QImage icon;
        QColor surface;
        const QString problem = checkRow(m.get(), u"contrast"_s, &icon, &surface);
        m->close();
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        const double k = icon.width() / 16.0;
        const auto at = [&](double x, double y) { return icon.pixelColor(int(x * k), int(y * k)); };
        const QColor band = at(8, 2.8), window = at(13.5, 6), cursor = at(9.5, 11);
        QVERIFY2(contrast(band, surface) >= 3.0, qPrintable(u"title band on the menu: %1:1"_s.arg(contrast(band, surface))));
        QVERIFY2(contrast(cursor, window) >= 7.0, qPrintable(u"prompt on the window: %1:1"_s.arg(contrast(cursor, window))));
        QVERIFY2(contrast(band, window) >= 2.5, qPrintable(u"title band on the window: %1:1"_s.arg(contrast(band, window))));
        // a plain title bar, one tone from side to side: the segmented band of Windows Terminal's own mark is not reproduced
        for(double x = 1; x < 15; x += 0.5) QCOMPARE(at(x, 2.8), band);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config(QDir::tempPath() + QStringLiteral("/tic-XXXXXX"));
    if(!config.isValid()) return 2;
    const QByteArray home = config.path().toUtf8();
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("EXPLORER_ICON_SET");
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + home + "/no-session-bus"));
    qputenv("HOME", home);
    qputenv("XDG_CONFIG_HOME", QByteArray(home + "/config"));
    qputenv("XDG_DATA_HOME", QByteArray(home + "/data"));
    qputenv("XDG_CACHE_HOME", QByteArray(home + "/cache"));
    qputenv("XDG_STATE_HOME", QByteArray(home + "/state"));
    QByteArray a0 = argv[0], a1 = "-p", a2 = "terminal-icon";
    char* appArgv[] = {a0.data(), a1.data(), a2.data(), nullptr};
    int appArgc = 3;
    Application app(appArgc, appArgv);
    g_app = &app;
    app.init();
    app.settings().load(QStringLiteral("terminal-icon"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    TerminalIconTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_terminalicon.moc"
