// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The icons of the commands that belong to the selection (docs/fidelity/image-actions.md): one drawing of our own per command, the same on the command bar, in "···"
// and in the context menu, in both icon themes and both schemes. What is compared is the picture on the screen against the SVG file of the repository,
// rendered here at the device size (never through the icon engine).
#include "application.h"
#include "explorercontextmenu.h"
#include "explorericons.h"
#include "explorerwallpaper.h"
#include "mainwindow.h"
#include "settings.h"
#include "synthetic_windows_set.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QAbstractItemView>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QPainter>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <functional>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
Application* g_app = nullptr;

struct Command { const char* button; const char* art; };
constexpr Command kCommands[] = {
    {"explorerSetBackground", "set-as-wallpaper"}, {"explorerRotateLeft", "rotate-left"}, {"explorerRotateRight", "rotate-right"}, {"explorerExtractAll", "extract-all"},
    {"explorerEmptyTrash", "recycle-empty"}, {"explorerRestoreAll", "recycle-restore-all"}, {"explorerRestoreSelected", "recycle-restore-selected"}, {"explorerEject", "eject"},
    {"explorerMount", "mount-image"},
};

QPalette palette(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
    p.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(28, 28, 28) : QColor(Qt::white));
    p.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
    return p;
}
// The file the repository ships for a scheme and a device size (the variant drawn for exactly that size, else the scalable one), its ink filled in.
QImage sourceArt(const QString& name, bool dark, int side) {
    const QString dir = QStringLiteral(CLEAN_SVG_DIR) + u'/';
    QString path;
    for(const QString& stem : QStringList{name + u"@%1"_s.arg(side), name})
        for(const QString& end : dark ? QStringList{u".dark.svg"_s, u".svg"_s} : QStringList{u".svg"_s})
            if(path.isEmpty() && QFile::exists(dir + stem + end)) path = dir + stem + end;
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return {};
    QSvgRenderer renderer(f.readAll().replace("currentColor", dark ? "#E0DFDF" : "#555555"));   // fill_dark / fill_light of icons/clean/mapping.json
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
int worstDifference(const QImage& shot, const QPoint& at, const QImage& expected, int enough = 256) {
    int worst = 0;
    for(int y = 0; y < expected.height(); ++y)
        for(int x = 0; x < expected.width(); ++x) {
            const QColor a = shot.pixelColor(at.x() + x, at.y() + y), b = expected.pixelColor(x, y);
            worst = qMax(worst, qMax(qAbs(a.red() - b.red()), qMax(qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue()))));
            if(worst >= enough) return worst;
        }
    return worst;
}
// Where in `area` (device px) of `shot` the drawing is, and how far the best place is from it.
int find(const QImage& shot, const QRect& area, const QImage& expected, QPoint* where = nullptr) {
    int best = 256;
    for(int y = qMax(0, area.top()); y + expected.height() <= qMin(shot.height(), area.bottom() + 1); ++y)
        for(int x = qMax(0, area.left()); x + expected.width() <= qMin(shot.width(), area.right() + 1); ++x)
            if(const int d = worstDifference(shot, QPoint(x, y), expected, best); d < best) { best = d; if(where) *where = QPoint(x, y); }
    return best;
}
QImage grabOf(QWidget* w) {
    QImage shot = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
    shot.setDevicePixelRatio(1);
    return shot;
}
QRect devicePx(const QRect& r, qreal dpr) { return QRect(qFloor(r.x() * dpr), qFloor(r.y() * dpr), qCeil(r.width() * dpr), qCeil(r.height() * dpr)); }
void keep(const QImage& shot, const QString& name) {
    if(qEnvironmentVariableIsSet("COMMANDICON_SHOTS")) { QDir().mkpath(qEnvironmentVariable("COMMANDICON_SHOTS")); shot.save(qEnvironmentVariable("COMMANDICON_SHOTS") + u'/' + name + u".png"_s); }
}
}   // namespace

class CommandIconsTest : public QObject {
    Q_OBJECT

    // Empty when the row `text` of the open `menu` shows the drawing.
    static QString checkRow(QMenu* menu, const QString& text, const char* art, bool dark, const QString& tag) {
        QAction* row = nullptr;
        for(QAction* a : menu->actions()) if(a->isVisible() && a->text().remove(u'&').section(u'\t', 0, 0) == text) row = a;
        if(!row) return tag + u": no row "_s + text;
        if(row->icon().isNull()) return tag + u": no icon on "_s + text;
        const qreal dpr = menu->devicePixelRatioF();
        const QImage shot = grabOf(menu);
        const QRect r = devicePx(menu->actionGeometry(row), dpr);
        const QColor surface = shot.pixelColor(qRound(6 * dpr), r.center().y());
        const int d = find(shot, QRect(0, r.top(), qRound(48 * dpr), r.height()), over(sourceArt(QString::fromLatin1(art), dark, qRound(16 * dpr)), surface));
        return d <= 2 ? QString() : tag + u": %1 is not %2.svg (difference %3)"_s.arg(text, QString::fromLatin1(art)).arg(d);
    }
    static QModelIndex childIndex(TabPage* page, const QString& name) {
        const auto* model = page->folderView()->model();
        for(int i = 0; i < model->rowCount(); ++i) if(model->index(i, 0).data().toString() == name) return model->index(i, 0);
        return {};
    }
    static bool rightClick(MainWindow& w, const QString& name, const std::function<void(QMenu*)>& inspect) {
        auto* fv = w.currentPage()->folderView();
        auto* cv = fv->childView();
        const QModelIndex idx = childIndex(w.currentPage(), name);
        if(!idx.isValid()) return false;
        cv->setCurrentIndex(idx);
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
        const QPoint pos = cv->viewport()->mapTo(fv, cv->visualRect(idx).center());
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
    std::unique_ptr<MainWindow> open(int width) {
        auto w = std::make_unique<MainWindow>(Fm::FilePath::fromLocalPath(root_.path().toUtf8().constData()));
        w->resize(width, 642);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        (void)QTest::qWaitFor([&] { return childIndex(w->currentPage(), u"foto.png"_s).isValid(); }, 5000);
        auto* cv = w->currentPage()->folderView()->childView();
        cv->selectionModel()->select(childIndex(w->currentPage(), u"foto.png"_s), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::qWait(450);   // the view announces a selection after a short timer
        return w;
    }
    std::unique_ptr<SyntheticWindows::Set> set_;
    QTemporaryDir root_{QDir::tempPath() + u"/ci-XXXXXX"_s};
    QTemporaryDir tools_{QDir::tempPath() + u"/ct-XXXXXX"_s};

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid() && tools_.isValid());
        QImage im(40, 20, QImage::Format_RGB32);
        im.fill(Qt::red);
        QVERIFY(im.save(root_.filePath(u"foto.png"_s)));
        { QFile f(tools_.filePath(u"gsettings"_s)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("#!/bin/sh\n"); f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); }
        auto& s = ExplorerWallpaper::seams();
        s.programDirectory = tools_.path(); s.environmentSet = true; s.environment = {u"X-Cinnamon"_s, u"cinnamon"_s};
        s.schemasSet = true; s.schemas = {{u"org.cinnamon.desktop.background"_s, {u"picture-uri"_s, u"picture-options"_s}}};
    }
    void init() { g_app->settings().load(u"command-icons"_s); }
    void cleanup() {
        g_app->settings().setClassicContextMenu(false);
        g_app->setWindowsIconTheme(false);
        set_.reset();
        QApplication::setPalette(palette(false));
    }

    // The 16 px box of the drawing in the middle of the 20 px icon box, one unit of the drawing = one logical pixel.
    void everyButtonCarriesItsDrawing_data() { themes(); }
    void everyButtonCarriesItsDrawing() {
        QFETCH(bool, windows);
        QFETCH(bool, dark);
        apply(windows, dark);
        MainWindow w(Fm::FilePath::fromLocalPath(root_.path().toUtf8().constData()));
        QStringList problems;
        for(const Command& c : kCommands) {
            auto* b = w.findChild<QToolButton*>(QString::fromLatin1(c.button));
            QVERIFY2(b, c.button);
            for(const qreal dpr : {1.0, 1.5, 2.0, 3.0}) {
                QImage got = b->icon().pixmap(QSize(20, 20), dpr, QIcon::Normal).toImage();
                got.setDevicePixelRatio(1);
                const QImage art = sourceArt(QString::fromLatin1(c.art), dark, qRound(16 * dpr));
                QVERIFY2(!art.isNull(), c.art);
                QCOMPARE(got.size(), QSize(qRound(20 * dpr), qRound(20 * dpr)));
                QImage box(got.size(), QImage::Format_ARGB32_Premultiplied);
                box.fill(Qt::transparent);
                { QPainter p(&box); p.drawImage((box.width() - art.width()) / 2, (box.height() - art.height()) / 2, art); }
                const QColor surface = dark ? QColor(28, 28, 28) : QColor(249, 249, 249);
                const int d = worstDifference(over(got, surface), {}, over(box, surface));
                if(d > 1) problems << u"%1 at %2: not %3.svg (difference %4)"_s.arg(QString::fromLatin1(c.button)).arg(dpr).arg(QString::fromLatin1(c.art)).arg(d);
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(u"\n  "_s + problems.join(u"\n  "_s)));
    }
    void theBarAndEveryMenuShowTheSameDrawing_data() { themes(); }
    void theBarAndEveryMenuShowTheSameDrawing() {
        QFETCH(bool, windows);
        QFETCH(bool, dark);
        apply(windows, dark);
        const QString theme = QString::fromLatin1(QTest::currentDataTag());
        const std::tuple<const char*, const char*, QString> pictures[] = {{"explorerSetBackground", "set-as-wallpaper", u"Definir como fundo de tela"_s},
                                                                          {"explorerRotateLeft", "rotate-left", u"Girar para a esquerda"_s},
                                                                          {"explorerRotateRight", "rotate-right", u"Girar para a direita"_s}};
        QStringList problems;
        {
            auto w = open(1440);
            auto* bar = w->findChild<QToolBar*>(u"explorerCommands"_s);
            const QImage shot = grabOf(bar);
            const qreal dpr = bar->devicePixelRatioF();
            keep(shot, theme + u"-bar-%1"_s.arg(dpr));
            for(const auto& [button, art, text] : pictures) {
                auto* b = w->findChild<QToolButton*>(QString::fromLatin1(button));
                QVERIFY2(b && b->isVisibleTo(bar) && b->isEnabled(), button);
                const QRect r = devicePx(QRect(b->mapTo(bar, QPoint()), b->size()), dpr);
                const QColor surface = shot.pixelColor(r.left() + qRound(3 * dpr), r.center().y());
                QPoint at;
                const int d = find(shot, QRect(r.left(), r.top(), qRound(32 * dpr), r.height()), over(sourceArt(QString::fromLatin1(art), dark, qRound(16 * dpr)), surface), &at);
                if(d > 2) problems << theme + u" bar: %1 is not %2.svg (difference %3)"_s.arg(QString::fromLatin1(button), QString::fromLatin1(art)).arg(d);
            }
        }
        {
            auto w = open(760);
            QMenu* more = w->findChild<QToolButton*>(u"explorerMore"_s)->menu();
            more->popup(w->mapToGlobal(QPoint(100, 100)));
            QTRY_VERIFY(more->isVisible());
            QTest::qWait(300);   // the fade
            keep(grabOf(more), theme + u"-more-%1"_s.arg(more->devicePixelRatioF()));
            for(const auto& [button, art, text] : pictures) if(const QString p = checkRow(more, text, art, dark, theme + u" more"_s); !p.isEmpty()) problems << p;
            more->close();
        }
        {
            auto w = open(1104);
            QVERIFY(rightClick(*w, u"foto.png"_s, [&](QMenu* m) {
                keep(grabOf(m), theme + u"-context-%1"_s.arg(m->devicePixelRatioF()));
                for(const auto& [button, art, text] : pictures) {
                    const QString row = qstrcmp(art, "set-as-wallpaper") ? text : u"Definir como fundo da área de trabalho"_s;
                    if(const QString p = checkRow(m, row, art, dark, theme + u" context"_s); !p.isEmpty()) problems << p;
                }
            }));
        }
        QVERIFY2(problems.isEmpty(), qPrintable(u"\n  "_s + problems.join(u"\n  "_s)));
    }
    void rotateRightIsTheMirrorOfRotateLeft() {
        for(const bool dark : {false, true})
            for(const int side : {16, 20, 24, 32, 40, 48, 64, 96}) {
                const QImage left = over(sourceArt(u"rotate-left"_s, dark, side), Qt::white), right = over(sourceArt(u"rotate-right"_s, dark, side), Qt::white);
                const QImage mirror = left.mirrored(true, false);
                int off = 0;   // the rasterizer is not exactly symmetrical at the sharp corner of the triangle
                for(int y = 0; y < side; ++y) for(int x = 0; x < side; ++x) if(worstDifference(right, QPoint(x, y), mirror.copy(x, y, 1, 1)) > 15) ++off;
                QVERIFY2(off <= 3 && (side != 16 || off == 0), qPrintable(u"%1 px: %2 pixels differ"_s.arg(side).arg(off)));
                QVERIFY(worstDifference(right, {}, left) > 100);
            }
    }
    // A command never borrows the generic picture of something else.
    void noCommandShowsAGenericPicture() {
        const QIcon generic[] = {ExplorerIcons::icon(u"image"_s), ExplorerIcons::icon(u"refresh"_s), ExplorerIcons::icon(u"archive"_s), ExplorerIcons::icon(u"delete"_s)};
        MainWindow w(Fm::FilePath::fromLocalPath(root_.path().toUtf8().constData()));
        QList<QImage> seen;
        for(const Command& c : kCommands) {
            auto* b = w.findChild<QToolButton*>(QString::fromLatin1(c.button));
            QVERIFY2(b && b->defaultAction(), c.button);
            const QImage got = b->defaultAction()->icon().pixmap(QSize(16, 16), 1.0).toImage().convertToFormat(QImage::Format_ARGB32);
            for(const QIcon& g : generic) QVERIFY2(got != g.pixmap(QSize(16, 16), 1.0).toImage().convertToFormat(QImage::Format_ARGB32), c.button);
            QVERIFY2(!seen.contains(got), c.button);
            seen << got;
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config(QDir::tempPath() + QStringLiteral("/cic-XXXXXX"));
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
    QByteArray a0 = argv[0], a1 = "-p", a2 = "command-icons";
    char* appArgv[] = {a0.data(), a1.data(), a2.data(), nullptr};
    int appArgc = 3;
    Application app(appArgc, appArgv);
    g_app = &app;
    app.init();
    app.settings().load(QStringLiteral("command-icons"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CommandIconsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_commandicons.moc"
