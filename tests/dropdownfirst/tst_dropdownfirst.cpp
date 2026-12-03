// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The FIRST opening of every dropdown of the top bars (docs/fidelity/dropdown-first-open.md): a brand-new main window, the dropdown opened by a REAL
// pointer click delivered to the QWindow (the widget overloads of QTest skip the platform path), compared with the SECOND opening and with the
// content the menu asks for (sizeHint). The three must agree: a popup that is smaller than its content is a clipped dropdown.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "exploreranimation.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/folderview.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QMenu>
#include <QImage>
#include <QAbstractItemView>
#include <QItemSelectionModel>
#include <QScreen>
#include <csignal>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
struct Opening { QRect geometry; QSize size, hint; QImage image; QStringList rows; bool ok = false;
                 QStringList clipped, blank;   // visible rows that leave the popup / that were painted without any ink
                 QStringList late; };          // Move/Resize events the popup got while it was already visible
QModelIndex fileIndex(QAbstractItemView* view, const QString& name) {
    for(int i = 0; i < view->model()->rowCount(); ++i) {
        const auto index = view->model()->index(i, 0);
        if(index.data().toString() == name) return index;
    }
    return {};
}
// What reached the popup between its aboutToShow and the end of the opening. A popup that is moved/resized AFTER it became visible makes the
// window system see a second geometry (Qt then sends the platform window the new position with the platform window's OLD size).
class LateGeometry final : public QObject {
public:
    LateGeometry(QMenu* menu, QStringList* sink) : QObject(menu), menu_(menu), sink_(sink) { menu->installEventFilter(this); }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == menu_ && menu_->isVisible() && (event->type() == QEvent::Move || event->type() == QEvent::Resize))
            sink_->append(event->type() == QEvent::Move ? u"move"_s : u"resize"_s);
        return false;
    }
private:
    QMenu* menu_; QStringList* sink_;
};
}  // namespace

class DropdownFirstOpenTest : public QObject {
    Q_OBJECT
    QTemporaryDir fx_;
    QString shots_ = qEnvironmentVariable("DROPDOWN_SHOTS");

    using WinPtr = std::unique_ptr<MainWindow>;
    WinPtr open(const QString& path, bool dark, int width = 1104) {
        QApplication::setPalette(paletteFor(dark));
        WinPtr w(new MainWindow(path.contains(u":///"_s) ? Fm::FilePath::fromUri(path.toUtf8().constData()) : Fm::FilePath::fromLocalPath(path.toUtf8().constData())));
        w->resize(width, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(qEnvironmentVariableIntValue("DROPDOWN_SETTLE_MS") ? 0 : 500);
        return w;
    }
    // QToolButton shows an InstantPopup menu through QMenu::exec(): the press does not return until the menu is closed. The state is
    // therefore read from a timer that runs inside that nested loop, after the popup had time to settle (what the user sees is the final state).
    static Opening openOnce(MainWindow& w, QToolButton* b, QMenu* menu) {
        Opening o;
        QTimer::singleShot(400, qApp, [&o, menu] {
            o.ok = menu->isVisible();
            if(!o.ok) return;
            o.geometry = menu->geometry(); o.size = menu->size(); o.hint = menu->sizeHint(); o.image = menu->grab().toImage();
            for(auto* a : menu->actions()) if(a->isVisible()) o.rows << (a->isSeparator() ? u"-"_s : a->text());
            // every visible row sits inside the popup and carries ink (text/icon), i.e. nothing was cut off or left unpainted
            const QColor background = o.image.pixelColor(menu->width() / 2, 2);
            for(auto* a : menu->actions()) {
                if(!a->isVisible() || a->isSeparator()) continue;
                const QRect r = menu->actionGeometry(a);
                if(!menu->rect().contains(r)) o.clipped << a->text();
                bool ink = false;
                for(int y = r.top(); y <= r.bottom() && !ink && y < o.image.height(); ++y)
                    for(int x = r.left() + 4; x < r.right() - 4 && x < o.image.width(); ++x)
                        if(o.image.pixelColor(x, y) != background) { ink = true; break; }
                if(!ink) o.blank << a->text();
            }
            menu->close();
        });
        QWindow* win = w.windowHandle();
        const QPoint p = b->mapTo(&w, b->rect().center());
        QTest::mouseMove(win, p); QTest::qWait(30);
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, p);    // a REAL pointer press on the QWindow; returns when the timer above closed the menu
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, QPoint(p.x(), p.y() + 60));
        QTest::qWait(50);
        return o;
    }
    void check(const QString& path, bool dark, const char* name) {
        auto w = open(path, dark);
        auto* b = w->findChild<QToolButton*>(QString::fromLatin1(name));
        QVERIFY2(b && b->isVisibleTo(w.get()) && b->menu(), name);
        QMenu* menu = b->menu();
        const Opening first = openOnce(*w, b, menu);
        QVERIFY2(first.ok, name);
        if(!shots_.isEmpty()) { QDir().mkpath(shots_); first.image.save(u"%1/%2-%3-first.png"_s.arg(shots_, QString::fromLatin1(name), dark ? u"dark"_s : u"light"_s)); }
        const Opening second = openOnce(*w, b, menu);
        QVERIFY2(second.ok, name);
        if(!shots_.isEmpty()) second.image.save(u"%1/%2-%3-second.png"_s.arg(shots_, QString::fromLatin1(name), dark ? u"dark"_s : u"light"_s));
        const QString tag = QString::fromLatin1(name) + (dark ? u" dark"_s : u" light"_s);
        const auto fmt = [](const Opening& o) { return u"%1x%2 hint %3x%4 at %5,%6"_s.arg(o.size.width()).arg(o.size.height()).arg(o.hint.width()).arg(o.hint.height()).arg(o.geometry.x()).arg(o.geometry.y()); };
        // the popup is as big as its content asks for, on the first opening as on the second
        QVERIFY2(first.size == first.hint, qPrintable(tag + u": first opening size != content hint: "_s + fmt(first)));
        QVERIFY2(second.size == second.hint, qPrintable(tag + u": second opening size != content hint: "_s + fmt(second)));
        QVERIFY2(first.size == second.size, qPrintable(tag + u": first "_s + fmt(first) + u" vs second "_s + fmt(second)));
        QVERIFY2(first.rows == second.rows, qPrintable(tag + u": rows differ: "_s + first.rows.join(u'|') + u" vs "_s + second.rows.join(u'|')));
        QVERIFY2(first.image == second.image, qPrintable(tag + u": first and second opening paint differently"_s));
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fx_.isValid());
        QDir().mkdir(fx_.filePath(u"pasta"_s));
        QFile t(fx_.filePath(u"nota.txt"_s)); QVERIFY(t.open(QIODevice::WriteOnly)); t.write("hello"); t.close();
        QImage im(8, 8, QImage::Format_RGB32); im.fill(Qt::red);
        QVERIFY(im.save(fx_.filePath(u"foto.png"_s)));
    }
    void cleanup() { QApplication::setPalette(paletteFor(false)); }

    void firstOpeningEqualsTheSecond_data() {
        QTest::addColumn<QString>("button"); QTest::addColumn<bool>("dark");
        for(const bool dark : {false, true})
            for(const char* n : {"explorerNew", "explorerSort", "explorerView", "explorerMore", "explorerAdvanced"})
                QTest::newRow(qPrintable(QString::fromLatin1(n) + (dark ? u"-dark"_s : u"-light"_s))) << QString::fromLatin1(n) << dark;
    }
    void firstOpeningEqualsTheSecond() {
        QFETCH(QString, button); QFETCH(bool, dark);
        check(fx_.path(), dark, button.toLatin1().constData());
    }

    // The popup of the photo of the user: "···" with NOTHING selected showed a 190 x 30 box (the QMenu's size before it was ever shown) with the first
    // row only. Whatever the selection and the width, the first opening shows every row, inside the popup, painted, and equal to the second opening.
    void moreMenuFirstOpeningShowsEveryRow_data() {
        QTest::addColumn<QStringList>("select"); QTest::addColumn<int>("width"); QTest::addColumn<QStringList>("head");
        const QStringList tail = {u"-"_s, u"Selecionar tudo"_s, u"Limpar seleção"_s, u"Inverter seleção"_s, u"-"_s, u"Propriedades"_s, u"Opções"_s};
        QTest::newRow("nothing-selected") << QStringList{} << 1104 << (QStringList{u"Fixar no Acesso rápido"_s} + tail);
        QTest::newRow("nothing-selected-760") << QStringList{} << 760 << (QStringList{u"Fixar no Acesso rápido"_s} + tail);
        QTest::newRow("folder") << QStringList{u"pasta"_s} << 1104
            << (QStringList{u"Compactar para arquivo ZIP"_s, u"Fixar no Acesso rápido"_s, u"Copiar caminho"_s} + tail);
        QTest::newRow("file") << QStringList{u"nota.txt"_s} << 1104
            << (QStringList{u"Compactar para arquivo ZIP"_s, u"Adicionar a favoritos"_s, u"Copiar caminho"_s} + tail);
        QTest::newRow("folder-and-file") << QStringList{u"pasta"_s, u"nota.txt"_s} << 1104
            << (QStringList{u"Compactar para arquivo ZIP"_s, u"Adicionar a favoritos"_s, u"Copiar caminho"_s} + tail);
        QTest::newRow("folder-760") << QStringList{u"pasta"_s} << 760
            << (QStringList{u"Compactar para arquivo ZIP"_s, u"Fixar no Acesso rápido"_s, u"Copiar caminho"_s} + tail);
        QTest::newRow("image-760-overflow") << QStringList{u"foto.png"_s} << 760 << QStringList{};   // the bar's extras lead the menu: only the common tail is fixed
    }
    void moreMenuFirstOpeningShowsEveryRow() {
        QFETCH(QStringList, select); QFETCH(int, width); QFETCH(QStringList, head);
        for(const bool dark : {false, true}) {
            auto w = open(fx_.path(), dark, width);
            if(!select.isEmpty()) {
                auto* view = w->currentPage()->folderView()->childView();
                view->selectionModel()->clearSelection();
                for(const QString& n : select) {
                    const QModelIndex i = fileIndex(view, n);
                    QVERIFY2(i.isValid(), qPrintable(n));
                    view->selectionModel()->select(i, QItemSelectionModel::Select | QItemSelectionModel::Rows);
                }
                QTest::qWait(450);   // FolderView announces the selection through a short timer
                QCOMPARE(int(w->currentPage()->selectedFiles().size()), int(select.size()));
            }
            auto* b = w->findChild<QToolButton*>(u"explorerMore"_s);
            QVERIFY(b && b->isVisibleTo(w.get()) && b->menu());
            QMenu* menu = b->menu();
            QStringList late;
            new LateGeometry(menu, &late);
            Opening first = openOnce(*w, b, menu);
            first.late = late; late.clear();
            QVERIFY(first.ok);
            Opening second = openOnce(*w, b, menu);
            second.late = late;
            QVERIFY(second.ok);
            const QString tag = (dark ? u"dark "_s : u"light "_s) + QString::number(width) + u" rows="_s + first.rows.join(u'|');
            if(!shots_.isEmpty()) { QDir().mkpath(shots_); first.image.save(u"%1/more-%2-%3-%4.png"_s.arg(shots_, QString::number(width), dark ? u"dark"_s : u"light"_s, QString::number(select.size()))); }
            // every row the selection and the width ask for is there (a menu cut down to its first row has none of the others)
            if(!head.isEmpty()) QCOMPARE(first.rows, head);
            else { QVERIFY2(first.rows.size() > 8, qPrintable(tag)); QVERIFY2(first.rows.contains(u"Girar para a direita"_s), qPrintable(tag)); QVERIFY2(first.rows.last() == u"Opções"_s, qPrintable(tag)); }
            // size == what the rows ask for == the second opening; no row leaves the popup or stays unpainted
            QVERIFY2(first.size == first.hint, qPrintable(tag + u": size %1x%2 hint %3x%4"_s.arg(first.size.width()).arg(first.size.height()).arg(first.hint.width()).arg(first.hint.height())));
            QVERIFY2(first.clipped.isEmpty(), qPrintable(tag + u": clipped: "_s + first.clipped.join(u'|')));
            QVERIFY2(first.blank.isEmpty(), qPrintable(tag + u": unpainted: "_s + first.blank.join(u'|')));
            QCOMPARE(first.rows, second.rows);
            QCOMPARE(first.size, second.size);
            QCOMPARE(first.geometry, second.geometry);
            QVERIFY2(first.image == second.image, qPrintable(tag + u": first and second opening paint differently"_s));
            // placement is the measured one: right edge on the button's right edge, 2 px under the bar (when it fits the screen)
            QToolBar* bar = w->findChild<QToolBar*>(u"explorerCommands"_s);
            const QRect avail = b->screen()->availableGeometry();
            const int right = b->mapToGlobal(b->rect().bottomRight()).x();
            const int below = bar->mapToGlobal(QPoint(0, bar->height() + 2)).y();
            QCOMPARE(first.geometry.right(), qMin(right, avail.right()));
            QCOMPARE(first.geometry.top(), below);
            // the window system gets ONE geometry for the popup: it is placed while it is still hidden, never moved/resized once visible
            QVERIFY2(first.late.isEmpty(), qPrintable(tag + u": the popup was "_s + first.late.join(u'+') + u"d after it became visible"_s));
            QVERIFY2(second.late.isEmpty(), qPrintable(tag + u": (second opening) the popup was moved/resized after it became visible"_s));
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"dropdownfirst-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    DropdownFirstOpenTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_dropdownfirst.moc"
