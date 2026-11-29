// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The START of the address bar (wave 23) against the Windows 11 measurements of .state/p8/w23-ref/address-start/RESUMO.md (docs/fidelity/address-bar-start.md).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "exploreranimation.h"
#include <QtTest>
#include <QDir>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QToolButton>
#include <QImage>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>
#include <csignal>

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
}   // namespace

class AddressStartTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QString shots_ = qEnvironmentVariable("ADDRESS_START_SHOTS");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    WinPtr openAt(bool dark, const QString& uri) {
        QApplication::setPalette(paletteFor(dark));
        const Fm::FilePath path = uri.startsWith(u'/') ? Fm::FilePath::fromLocalPath(uri.toUtf8().constData()) : Fm::FilePath::fromUri(uri.toUtf8().constData());
        WinPtr w(new PCManFM::MainWindow(path));
        w->resize(1280, 700); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        return w;
    }
    static Fm::PathBar* barOf(PCManFM::MainWindow* w) { return w->findChild<Fm::PathBar*>(); }
    void shot(PCManFM::MainWindow* w, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        w->grab(QRect(0, 0, 700, 90)).save(shots_ + u'/' + name + u".png"_s);
    }
private Q_SLOTS:
    void initTestCase() { QVERIFY(root_.isValid()); QVERIFY(QDir().mkpath(root_.filePath(u"A/B"_s))); QVERIFY(QDir().mkpath(root_.filePath(u"A/C"_s))); }
    void geometryProbe() {
        for(const QString& uri : {u"home:///"_s, u"computer:///"_s, QStringLiteral("/dev/shm")}) {
            auto w = openAt(true, uri);
            auto* bar = barOf(w.get());
            QVERIFY(bar);
            auto* area = bar->findChild<QScrollArea*>();
            qInfo() << uri << "bar" << bar->mapTo(w.get(), QPoint(0, 0)) << bar->size() << "area" << area->mapTo(w.get(), QPoint(0, 0)) << area->size();
            auto* layout = area->widget()->layout();
            for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget()))
                qInfo() << "  seg" << b->text() << b->mapTo(w.get(), QPoint(0, 0)) << b->size() << "icon" << b->iconSize() << "style" << b->toolButtonStyle() << "chev" << b->property("explorerChevron") << b->property("explorerChevronActive");
        }
    }
    void captures() {
        if(shots_.isEmpty()) QSKIP("ADDRESS_START_SHOTS not set");
        for(const bool dark : {false, true}) {
            const QString t = dark ? u"dark"_s : u"light"_s;
            for(const auto& [name, uri] : {std::pair<QString, QString>{u"home"_s, u"home:///"_s}, {u"pc"_s, u"computer:///"_s}, {u"folder"_s, root_.filePath(u"A/B"_s)}}) {
                auto w = openAt(dark, uri);
                shot(w.get(), name + u"-"_s + t + u"-dpr%1"_s.arg(qApp->devicePixelRatio()));
            }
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
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"address-start-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    AddressStartTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_addressstart.moc"
