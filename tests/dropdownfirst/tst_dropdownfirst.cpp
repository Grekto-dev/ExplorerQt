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
struct Opening { QRect geometry; QSize size, hint; QImage image; QStringList rows; bool ok = false; };
}  // namespace

class DropdownFirstOpenTest : public QObject {
    Q_OBJECT
    QTemporaryDir fx_;
    QString shots_ = qEnvironmentVariable("DROPDOWN_SHOTS");

    using WinPtr = std::unique_ptr<MainWindow>;
    WinPtr open(const QString& path, bool dark) {
        QApplication::setPalette(paletteFor(dark));
        WinPtr w(new MainWindow(path.contains(u":///"_s) ? Fm::FilePath::fromUri(path.toUtf8().constData()) : Fm::FilePath::fromLocalPath(path.toUtf8().constData())));
        w->resize(1104, 642); w->show();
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
