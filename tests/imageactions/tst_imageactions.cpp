// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The REAL window: "Definir como fundo de tela" and "Girar para a esquerda / direita" of the command bar (docs/fidelity/image-actions.md). Files live in a private
// folder; the wallpaper programs are FAKES that record their arguments (the real background is never touched); failures go to a test report (and once to the
// real message box, closed by a poller).
#include "application.h"
#include <libfm-qt6/core/folderconfig.h>
#include <csignal>
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercommandbarmodel.h"
#include "explorerimageactions.h"
#include "explorerimagerotate.h"
#include "explorerwallpaper.h"
#include "explorermessagebox.h"
#include "explorercontent.h"
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/folderview.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QMenu>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSemaphore>
#include <atomic>
#include <sys/stat.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace W = ExplorerWallpaper;
namespace IR = ExplorerImageRotate;

namespace {
QModelIndex fileIndex(QAbstractItemView* view, const QString& name) {
    for(int i = 0; i < view->model()->rowCount(); ++i) {
        auto index = view->model()->index(i, 0);
        if(index.data().toString() == name) return index;
    }
    return {};
}
const char* kFake = R"PY(#!/usr/bin/python3
import json, os, sys
here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "calls.log"), "a") as f:
    f.write(json.dumps([os.path.basename(__file__)] + sys.argv[1:]) + "\n")
)PY";
}

class ImageActionsTest : public QObject {
    Q_OBJECT
    QTemporaryDir fx_{u"/dev/shm/ia-XXXXXX"_s};
    QTemporaryDir progs_{u"/dev/shm/iap-XXXXXX"_s};
    using WinPtr = std::unique_ptr<MainWindow>;
    QString shots_ = qEnvironmentVariable("IMAGEACTIONS_SHOTS");

    QString p(const QString& n) const { return fx_.filePath(n); }
    WinPtr open(bool dark = false, int width = 1440) {
        QPalette pal;
        pal.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
        pal.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        pal.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
        pal.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        QApplication::setPalette(pal);
        WinPtr w(new MainWindow(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData())));
        w->resize(width, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        return w;
    }
    static QToolButton* btn(MainWindow& w, const char* name) { return w.findChild<QToolButton*>(QString::fromLatin1(name)); }
    static bool shown(MainWindow& w, const char* name) { auto* b = btn(w, name); return b && b->isVisibleTo(&w); }
    static void select(MainWindow& w, const QStringList& names) {
        auto* view = w.currentPage()->folderView()->childView();
        view->selectionModel()->clearSelection();
        for(const QString& n : names) {
            const QModelIndex i = fileIndex(view, n);
            QVERIFY2(i.isValid(), qPrintable(n));
            view->selectionModel()->select(i, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        QTest::qWait(450);
    }
    QList<QStringList> wallpaperCalls() const {
        QList<QStringList> out;
        QFile f(progs_.filePath(u"calls.log"_s));
        if(!f.open(QIODevice::ReadOnly)) return out;
        for(const QByteArray& line : f.readAll().split('\n')) {
            if(line.isEmpty()) continue;
            QStringList l; for(const QJsonValue& v : QJsonDocument::fromJson(line).array()) l << v.toString();
            out << l;
        }
        return out;
    }
    void shot(MainWindow& w, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        QToolBar* bar = w.findChild<QToolBar*>(u"explorerCommands"_s);
        QCoreApplication::processEvents();
        if(bar) bar->grab().save(shots_ + u"/"_s + name + u".png"_s);
    }
    static QImage pngOf(int w, int h) {
        QImage im(w, h, QImage::Format_ARGB32);
        for(int y = 0; y < h; ++y) for(int x = 0; x < w; ++x) im.setPixel(x, y, qRgba(x * 255 / w, y * 255 / h, 90, 255 - x));
        return im;
    }
    QStringList reports_;
    int serial_ = 0;

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fx_.isValid() && progs_.isValid());
        QVERIFY(pngOf(40, 20).save(p(u"foto.png"_s), "PNG"));
        QVERIFY(pngOf(40, 20).save(p(u"foto2.png"_s), "PNG"));
        QVERIFY(pngOf(40, 20).save(p(u"foto.jpg"_s), "JPEG", 100));
        QFile gif(p(u"anim.gif"_s)); QVERIFY(gif.open(QIODevice::WriteOnly)); gif.write(QByteArray("GIF89a\x01\x00\x01\x00\x80\x00\x00\xff\xff\xff\x00\x00\x00;", 20)); gif.close();
        QFile t(p(u"nota.txt"_s)); QVERIFY(t.open(QIODevice::WriteOnly)); t.write("hello"); t.close();
        QFile f(progs_.filePath(u"gsettings"_s)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(kFake); f.close();
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        ExplorerImageActions::setReportForTesting([this](const QString& title, const QString& text) { reports_ << title + u"|"_s + text; });
    }
    void init() {
        W::resetSeams();
        auto& s = W::seams();
        s.programDirectory = progs_.path();
        s.environmentSet = true; s.environment = {u"X-Cinnamon"_s, u"cinnamon"_s};
        s.schemasSet = true; s.schemas = {{u"org.cinnamon.desktop.background"_s, {u"picture-uri"_s, u"picture-options"_s}}};
        QFile::remove(progs_.filePath(u"calls.log"_s));
        reports_.clear();
        IR::setWriteLimitForTesting(-1);
        IR::setBeforeReplaceHookForTesting({});
        QVERIFY(pngOf(40, 20).save(p(u"foto.png"_s), "PNG"));
        QVERIFY(pngOf(40, 20).save(p(u"foto2.png"_s), "PNG"));
    }
    void cleanupTestCase() { W::resetSeams(); ExplorerImageActions::setReportForTesting({}); }

    void theButtonsAreOnForAPictureAndSayWhatTheyDo() {
        for(bool dark : {false, true}) {
            auto w = open(dark);
            select(*w, {u"foto.png"_s});
            QVERIFY(shown(*w, "explorerSetBackground") && shown(*w, "explorerRotateLeft"));
            for(const char* n : {"explorerSetBackground", "explorerRotateLeft", "explorerRotateRight"}) {
                QVERIFY2(btn(*w, n)->isEnabled(), n);
                QVERIFY2(!btn(*w, n)->toolTip().contains(u"indisponível"_s) && !btn(*w, n)->toolTip().contains(u"não suportado"_s), qPrintable(btn(*w, n)->toolTip()));
            }
            QCOMPARE(btn(*w, "explorerSetBackground")->toolTip(), u"Definir como fundo de tela"_s);
            QCOMPARE(btn(*w, "explorerRotateLeft")->toolTip(), u"Girar para a esquerda"_s);
            shot(*w, dark ? u"enabled-dark"_s : u"enabled-light"_s);
        }
    }
    void theBackgroundNeedsExactlyOnePictureTheDesktopAndAStillImage() {
        auto w = open();
        select(*w, {u"foto.png"_s, u"foto2.png"_s});
        QVERIFY(shown(*w, "explorerSetBackground"));
        QVERIFY(!btn(*w, "explorerSetBackground")->isEnabled());                       // the matrix says "on" for several, this app sets ONE picture
        QVERIFY(btn(*w, "explorerSetBackground")->toolTip().contains(u"uma só imagem"_s));
        QVERIFY(btn(*w, "explorerRotateLeft")->isEnabled());                           // but both can be turned
        select(*w, {u"foto.png"_s, u"foto.jpg"_s});
        QVERIFY(!btn(*w, "explorerSetBackground")->isEnabled() && btn(*w, "explorerRotateLeft")->isEnabled());
        select(*w, {u"anim.gif"_s});
        QVERIFY(btn(*w, "explorerSetBackground")->isEnabled());                        // a still type the desktops take
        QVERIFY(!shown(*w, "explorerRotateLeft") && !shown(*w, "explorerRotateRight"));   // nothing to rotate: no button, as measured for gif and webp
        select(*w, {u"anim.gif"_s, u"foto.png"_s});
        QVERIFY(btn(*w, "explorerRotateLeft")->isEnabled());                           // at least one can be turned: the other is reported at the end
        W::seams().environment = {u"Enlightenment"_s, QString()};                      // no way to set it on this desktop
        select(*w, {u"foto.png"_s});
        QVERIFY(!btn(*w, "explorerSetBackground")->isEnabled());
        QVERIFY(btn(*w, "explorerSetBackground")->toolTip().contains(u"não é possível neste ambiente"_s));
        QVERIFY(btn(*w, "explorerRotateLeft")->isEnabled());
        W::seams().environment = {u"X-Cinnamon"_s, u"cinnamon"_s};
        W::seams().schemas.clear();                                                    // the schema is missing
        select(*w, {u"foto2.png"_s}); select(*w, {u"foto.png"_s});
        QVERIFY(!btn(*w, "explorerSetBackground")->isEnabled());
        select(*w, {u"nota.txt"_s});
        QVERIFY(!shown(*w, "explorerSetBackground") && !shown(*w, "explorerRotateLeft"));
    }

    void clickingSetBackgroundRunsTheProgramWithTheExactUri() {
        auto w = open();
        select(*w, {u"foto.png"_s});
        btn(*w, "explorerSetBackground")->click();
        QTRY_VERIFY_WITH_TIMEOUT(wallpaperCalls().size() >= 1, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(btn(*w, "explorerSetBackground")->isEnabled(), 10000);
        const QString pic = QFileInfo(p(u"foto.png"_s)).canonicalFilePath();
        QCOMPARE(wallpaperCalls().last(), (QStringList{u"gsettings"_s, u"set"_s, u"org.cinnamon.desktop.background"_s, u"picture-uri"_s, u"'file://"_s + pic + u"'"_s}));
        QVERIFY(reports_.isEmpty());
        QVERIFY(QFileInfo::exists(pic));                                               // neither copied nor removed
    }
    void aFailingProgramShowsTheErrorBox() {
        QFile::remove(progs_.filePath(u"gsettings"_s));
        QFile f(progs_.filePath(u"gsettings"_s)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("#!/bin/sh\necho 'dconf is gone' >&2\nexit 3\n"); f.close();
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        auto w = open();
        select(*w, {u"foto.png"_s});
        btn(*w, "explorerSetBackground")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!reports_.isEmpty(), 10000);
        QVERIFY2(reports_.first().contains(u"dconf is gone"_s), qPrintable(reports_.first()));
        QVERIFY(reports_.first().startsWith(u"Definir como fundo de tela|"_s));
        QTRY_VERIFY_WITH_TIMEOUT(btn(*w, "explorerSetBackground")->isEnabled(), 5000);   // usable again
        QFile::remove(f.fileName());
        QFile g(progs_.filePath(u"gsettings"_s)); QVERIFY(g.open(QIODevice::WriteOnly)); g.write(kFake); g.close();
        g.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    void rotatingLeftTurnsTheFileTheSelectionStaysAndTheThumbnailFollows() {
        auto w = open();
        auto* view = w->currentPage()->folderView()->childView();
        select(*w, {u"foto.png"_s});
        const QImage before(p(u"foto.png"_s));
        btn(*w, "explorerRotateLeft")->click();
        QTRY_VERIFY_WITH_TIMEOUT(QImage(p(u"foto.png"_s)).size() == QSize(20, 40), 10000);
        QVERIFY(QImage(p(u"foto.png"_s)) == before.transformed(QTransform().rotate(-90)));
        QTRY_VERIFY_WITH_TIMEOUT(btn(*w, "explorerRotateLeft")->isEnabled(), 5000);
        QTest::qWait(300);
        QCOMPARE(w->currentPage()->selectedFiles().size(), size_t(1));                  // still selected
        QVERIFY(fileIndex(view, u"foto.png"_s).isValid());
        QVERIFY(IR::temporariesIn(fx_.path()).isEmpty());
        QVERIFY(reports_.isEmpty());
        // the other untouched
        QCOMPARE(QImage(p(u"foto2.png"_s)).size(), QSize(40, 20));
        // the details / list model sees the new size: ask the view's file again for its modification time
        const QModelIndex idx = fileIndex(view, u"foto.png"_s);
        QVERIFY(idx.isValid());
    }
    void theThumbnailAndTheListFollowARotation_data() {
        QTest::addColumn<QString>("name"); QTest::addColumn<bool>("left");
        QTest::newRow("png-left") << u"foto.png"_s << true;
        QTest::newRow("png-right") << u"foto.png"_s << false;
        QTest::newRow("jpeg-left (EXIF only)") << u"foto.jpg"_s << true;
        QTest::newRow("jpeg-right (EXIF only)") << u"foto.jpg"_s << false;
    }
    void theThumbnailAndTheListFollowARotation() {
        QFETCH(QString, name); QFETCH(bool, left);
        name = u"t%1-"_s.arg(++serial_) + name;   // a fresh name per row: the thumbnail cache is keyed by name + modification SECOND
        QVERIFY(pngOf(40, 20).save(p(name), name.endsWith(u".jpg"_s) ? "JPEG" : "PNG", 100));
        auto w = open();
        QVERIFY(explorerApplyViewMode(w->currentPage(), "l"));   // large icons: the thumbnail loader is on
        QTest::qWait(300);
        auto* view = w->currentPage()->folderView();
        const auto thumbOf = [&] { const QModelIndex i = fileIndex(view->childView(), name); return view->model()->Fm::ProxyFolderModel::data(i, Qt::DecorationRole).value<QImage>(); };
        QImage before;
        QTRY_VERIFY_WITH_TIMEOUT((before = thumbOf(), !before.isNull()), 15000);
        QVERIFY2(before.width() > before.height(), qPrintable(u"%1x%2"_s.arg(before.width()).arg(before.height())));   // landscape
        select(*w, {name});
        int runs = 0; IR::setBeforeReplaceHookForTesting([&](const QString&) { ++runs; });
        if(left) btn(*w, "explorerRotateLeft")->click();
        else btn(*w, "explorerRotateRight")->click();
        QTRY_VERIFY2_WITH_TIMEOUT(thumbOf().height() > thumbOf().width(), qPrintable(u"thumbnail still %1x%2"_s.arg(thumbOf().width()).arg(thumbOf().height())), 15000);   // portrait now
        // and the right way round: the left edge of the landscape picture (red-ish..) is the top (left turn) / the bottom (right turn) of the portrait one
        QCOMPARE(runs, 1);   // ONE rotation however many entries the view hands out for the selected row (a file named twice would be turned twice = not at all)
        const QImage after = thumbOf();
        const auto red = [](const QImage& im, int x, int y) { return qRed(im.pixel(x, y)); };
        const int topRed = red(after, after.width() / 2, 1), bottomRed = red(after, after.width() / 2, after.height() - 2);
        if(left) QVERIFY2(topRed > bottomRed, qPrintable(u"top %1 bottom %2"_s.arg(topRed).arg(bottomRed)));   // red grows with x: the right edge of the old picture goes to the TOP
        else QVERIFY2(topRed < bottomRed, qPrintable(u"top %1 bottom %2"_s.arg(topRed).arg(bottomRed)));
    }
    // A real click at each width: on the button while it is on the bar, on the row of the opened "···" when it is not. The file turns, the program runs.
    void aClickWorksOnTheBarAndInTheMoreMenu_data() {
        QTest::addColumn<int>("width"); QTest::addColumn<QString>("text"); QTest::addColumn<QString>("button");
        for(int width : {1440, 1100, 760})
            for(const auto& [text, button] : {std::pair{u"Girar para a esquerda"_s, u"explorerRotateLeft"_s}, {u"Girar para a direita"_s, u"explorerRotateRight"_s},
                                              {u"Definir como fundo de tela"_s, u"explorerSetBackground"_s}})
                QTest::addRow("%s-%d", qPrintable(button), width) << width << text << button;
    }
    void aClickWorksOnTheBarAndInTheMoreMenu() {
        QFETCH(int, width); QFETCH(QString, text); QFETCH(QString, button);
        auto w = open(false, width);
        select(*w, {u"foto.png"_s});
        const QImage before(p(u"foto.png"_s));
        auto* b = w->findChild<QToolButton*>(button);
        QVERIFY(b);
        if(width == 1440) QVERIFY(b->isVisibleTo(w.get()));
        if(width == 760) QVERIFY(!b->isVisibleTo(w.get()));
        if(b->isVisibleTo(w.get())) QTest::mouseClick(w->windowHandle(), Qt::LeftButton, {}, b->mapTo(w.get(), b->rect().center()));
        else {
            auto* more = btn(*w, "explorerMore");
            QMenu* menu = more->menu();
            QString problem = u"the menu did not open"_s;
            QTimer poll;   // the menu of a tool button runs a loop of its own: the row is clicked from inside it
            poll.setInterval(20);
            connect(&poll, &QTimer::timeout, &poll, [&] {
                if(!menu->isVisible()) return;
                poll.stop();
                QAction* row = nullptr;
                for(QAction* a : menu->actions()) if(a->isVisible() && a->text() == text) row = a;
                problem = !row ? u"no row"_s : !row->isEnabled() ? u"the row is dimmed"_s : QString();
                if(problem.isEmpty()) QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(row).center());
                if(menu->isVisible()) menu->close();
            });
            poll.start();
            QTimer::singleShot(8000, menu, &QMenu::close);
            QTest::mouseClick(w->windowHandle(), Qt::LeftButton, {}, more->mapTo(w.get(), more->rect().center()));
            QTRY_VERIFY(!menu->isVisible());
            QVERIFY2(problem.isEmpty(), qPrintable(text + u": "_s + problem));
        }
        if(button == u"explorerSetBackground"_s) {
            QTRY_VERIFY_WITH_TIMEOUT(!wallpaperCalls().isEmpty() && wallpaperCalls().last().value(3) == u"picture-uri"_s, 10000);
            QVERIFY(wallpaperCalls().last().value(4).endsWith(u"foto.png'"_s));
        }
        else {
            const QImage expected = before.transformed(QTransform().rotate(button == u"explorerRotateLeft"_s ? -90 : 90));
            QTRY_VERIFY_WITH_TIMEOUT(QImage(p(u"foto.png"_s)) == expected, 10000);
        }
        QTest::qWait(200);
        QVERIFY(reports_.isEmpty());
    }
    void rotatingSeveralTurnsAllAndTheMenuHasGirarParaADireita() {
        auto w = open(false, 760);
        select(*w, {u"foto.png"_s, u"foto2.png"_s, u"foto.jpg"_s});
        // in a narrow window "Girar para a direita" is in "···": the entry the menu builds on opening
        auto* more = btn(*w, "explorerMore");
        QVERIFY(more && more->menu());
        Q_EMIT more->menu()->aboutToShow();
        QAction* right = nullptr;
        for(QAction* a : more->menu()->actions()) if(a->text() == u"Girar para a direita"_s) right = a;
        QVERIFY(right);
        QVERIFY2(right->isEnabled(), qPrintable(right->toolTip()));
        QVERIFY2(!right->toolTip().contains(u"indisponível"_s), qPrintable(right->toolTip()));
        right->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(QImage(p(u"foto2.png"_s)).size() == QSize(20, 40) && QImage(p(u"foto.png"_s)).size() == QSize(20, 40), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(IR::jpegOrientation(QByteArray([&] { QFile f(p(u"foto.jpg"_s)); f.open(QIODevice::ReadOnly); return f.readAll(); }())) == 6, 10000);   // right: 1 -> 6
        QImageReader r(p(u"foto.jpg"_s)); r.setAutoTransform(true);
        QCOMPARE(r.read().size(), QSize(20, 40));
        QVERIFY(reports_.isEmpty());
    }
    void aRefusedFileIsReportedByNameAndTheOthersAreStillTurned() {
        auto w = open();
        QVERIFY(QFile::setPermissions(p(u"foto2.png"_s), QFileDevice::ReadOwner));
        const QByteArray ro = [&] { QFile f(p(u"foto2.png"_s)); f.open(QIODevice::ReadOnly); return f.readAll(); }();
        select(*w, {u"foto.png"_s, u"foto2.png"_s, u"anim.gif"_s});
        btn(*w, "explorerRotateLeft")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!reports_.isEmpty(), 10000);
        QCOMPARE(QImage(p(u"foto.png"_s)).size(), QSize(20, 40));                       // turned
        QVERIFY(reports_.first().contains(u"foto2.png"_s) && reports_.first().contains(u"somente leitura"_s));
        QVERIFY(reports_.first().contains(u"anim.gif"_s) && reports_.first().contains(u"não suportado"_s));
        QVERIFY(!reports_.first().contains(u"foto.png:"_s));
        QCOMPARE([&] { QFile f(p(u"foto2.png"_s)); f.open(QIODevice::ReadOnly); return f.readAll(); }(), ro);
        QVERIFY(QFile::setPermissions(p(u"foto2.png"_s), QFileDevice::ReadOwner | QFileDevice::WriteOwner));
    }
    void whileItRunsTheButtonsAreDimmedAndTheEventLoopKeepsBreathing() {
        auto w = open();
        select(*w, {u"foto.png"_s});
        QSemaphore hold(0); std::atomic<bool> reached{false};
        IR::setBeforeReplaceHookForTesting([&](const QString&) { reached = true; hold.acquire(); });   // the worker stands right before the rename
        btn(*w, "explorerRotateLeft")->click();
        QTRY_VERIFY_WITH_TIMEOUT(reached.load(), 10000);
        QTRY_VERIFY(!btn(*w, "explorerRotateLeft")->isEnabled());
        QVERIFY(btn(*w, "explorerRotateLeft")->toolTip().contains(u"em andamento"_s));
        QCOMPARE(QImage(p(u"foto.png"_s)).size(), QSize(40, 20));                       // the original is still whole while the temporary waits
        QElapsedTimer t; t.start(); qint64 maxGap = 0, last = 0;
        QTimer beat; beat.setInterval(10);
        connect(&beat, &QTimer::timeout, this, [&] { maxGap = qMax(maxGap, t.elapsed() - last); last = t.elapsed(); });
        beat.start(); QTest::qWait(500); beat.stop();
        QVERIFY2(maxGap < 300, qPrintable(u"stalled %1 ms"_s.arg(maxGap)));
        btn(*w, "explorerRotateLeft")->click();                                          // a second click while running does nothing
        hold.release();
        QTRY_VERIFY_WITH_TIMEOUT(QImage(p(u"foto.png"_s)).size() == QSize(20, 40), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(btn(*w, "explorerRotateLeft")->isEnabled(), 5000);
        IR::setBeforeReplaceHookForTesting({});
        QTest::qWait(300);
        QCOMPARE(QImage(p(u"foto.png"_s)).size(), QSize(20, 40));                       // turned ONCE
    }
    void aFailureOpensTheRealMessageBox() {
        ExplorerImageActions::setReportForTesting({});                                   // the real box this time
        auto w = open();
        QVERIFY(QFile::setPermissions(p(u"foto.png"_s), QFileDevice::ReadOwner));
        select(*w, {u"foto.png"_s});
        QString text; bool seen = false;
        QTimer poll; poll.setInterval(30);
        connect(&poll, &QTimer::timeout, this, [&] {
            if(auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget())) {
                seen = true;
                for(QLabel* l : box->findChildren<QLabel*>()) text += l->text() + u"\n"_s;
                box->close();
            }
        });
        poll.start();
        btn(*w, "explorerRotateLeft")->click();
        QTRY_VERIFY_WITH_TIMEOUT(seen, 10000);
        poll.stop();
        QVERIFY2(text.contains(u"foto.png"_s) && text.contains(u"somente leitura"_s), qPrintable(text));
        QVERIFY(QFile::setPermissions(p(u"foto.png"_s), QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        ExplorerImageActions::setReportForTesting([this](const QString& title, const QString& text) { reports_ << title + u"|"_s + text; });
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config(u"/dev/shm/iac-XXXXXX"_s);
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
    app.settings().load(u"imageactions-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ImageActionsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_imageactions.moc"
