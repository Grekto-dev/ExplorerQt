// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The REAL command bar follows the nature of the folder and the selection (docs/fidelity/commandbar-by-folder.md): buttons shown/hidden/enabled in place
// (never rebuilt: same objects, focus kept), the group of the selection behind its divider, what a narrow window sends to "···", no overlap, light and dark.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "exploreranimation.h"
#include "explorercommandbarmodel.h"
#include "explorerwallpaper.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/folderview.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QMenu>
#include <QImage>
#include <QLineEdit>
#include <QTranslator>
#include <QScopeGuard>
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
QModelIndex fileIndex(QAbstractItemView* view, const QString& name) {
    for(int i = 0; i < view->model()->rowCount(); ++i) {
        auto index = view->model()->index(i, 0);
        if(index.data().toString() == name) return index;
    }
    return {};
}
}  // namespace

class CommandBarTest : public QObject {
    Q_OBJECT
    QTemporaryDir fx_;
    QTemporaryDir tools_;
    QString shots_ = qEnvironmentVariable("COMMANDBAR_SHOTS");
    using WinPtr = std::unique_ptr<MainWindow>;

    WinPtr open(const QString& path, bool dark = false, int width = 1104) {
        QApplication::setPalette(paletteFor(dark));
        WinPtr w(new MainWindow(path.contains(u":///"_s) ? Fm::FilePath::fromUri(path.toUtf8().constData()) : Fm::FilePath::fromLocalPath(path.toUtf8().constData())));
        w->resize(width, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        return w;
    }
    static QToolButton* btn(MainWindow& w, const char* name) { return w.findChild<QToolButton*>(QString::fromLatin1(name)); }
    static QAbstractButton* abtn(MainWindow& w, const char* name) { return w.findChild<QAbstractButton*>(QString::fromLatin1(name)); }
    static bool shown(MainWindow& w, const char* name) { auto* b = abtn(w, name); return b && b->isVisibleTo(&w); }
    static void select(MainWindow& w, const QStringList& names) {
        auto* page = w.currentPage();
        auto* view = page->folderView()->childView();
        view->selectionModel()->clearSelection();
        for(const QString& n : names) {
            (void)QTest::qWaitFor([&] { return fileIndex(view, n).isValid(); }, 5000);
            const QModelIndex i = fileIndex(view, n);
            QVERIFY2(i.isValid(), qPrintable(n));
            view->selectionModel()->select(i, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        // FolderView announces a selection change through a short timer: wait for the page's status text, then for the bar
        QTest::qWait(450);
        if(qEnvironmentVariableIsSet("COMMANDBAR_DEBUG")) for(const auto& f : page->selectedFiles()) qWarning("sel %s mime=%s", f->name().c_str(), f->mimeType() ? f->mimeType()->name() : "?");
    }
    // A folder with one file of each kind (the type is told by the name).
    QString kinds() {
        const QString dir = fx_.path() + u"-kinds"_s;
        if(QDir(dir).exists()) return dir;
        QDir().mkpath(dir + u"/pasta"_s);
        for(const char* n : {"arq.zip", "arq.7z", "arq.tar.gz", "arq.rar", "disco.iso", "prog.exe", "fonte.ttf", "doc.pdf", "doc.docx", "nota.txt", "som.mp3", "filme.mp4", "vetor.svg", "anim.gif",
                             "icone.ico", "foto.webp"}) { QFile x(dir + u'/' + QString::fromLatin1(n)); if(x.open(QIODevice::WriteOnly)) x.write("x"); }
        QImage im(8, 8, QImage::Format_RGB32); im.fill(Qt::red);
        for(const char* n : {"foto.png", "foto.jpg", "foto.bmp"}) (void)im.save(dir + u'/' + QString::fromLatin1(n));
        return dir;
    }
    void shot(MainWindow& w, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        QToolBar* bar = w.findChild<QToolBar*>(u"explorerCommands"_s);
        QCoreApplication::processEvents();
        if(bar) bar->grab().save(shots_ + u"/"_s + name + u".png"_s);
    }
    // what "···" lists, filled as when it opens; with `enabled` only the rows that can be used
    static QStringList menuTexts(MainWindow& w, bool enabled = false) {
        QMenu* menu = btn(w, "explorerMore")->menu();
        Q_EMIT menu->aboutToShow();
        QStringList texts;
        for(auto* a : menu->actions()) if(a->isVisible() && !a->isSeparator() && (!enabled || a->isEnabled())) texts << a->text();
        return texts;
    }
    static QList<QAbstractButton*> visibleButtons(MainWindow& w) {
        QList<QAbstractButton*> out;
        QToolBar* bar = w.findChild<QToolBar*>(u"explorerCommands"_s);
        for(auto* b : bar->findChildren<QAbstractButton*>()) if(b->isVisibleTo(bar)) out << b;
        std::sort(out.begin(), out.end(), [bar](QAbstractButton* a, QAbstractButton* b) { return a->mapTo(bar, QPoint()).x() < b->mapTo(bar, QPoint()).x(); });
        return out;
    }

    static constexpr const char* kExtras[] = {"explorerEmptyTrash", "explorerRestoreAll", "explorerRestoreSelected", "explorerSetBackground", "explorerRotateLeft",
                                              "explorerRotateRight", "explorerExtractAll", "explorerEject"};
    // Empty, or the first thing wrong with the bar between 1920 px and the narrowest window: in steps, and pixel by pixel where a button leaves.
    static QString sweep(MainWindow& w) {
        constexpr int kStep = 23;
        int fineDownTo = 1920;
        QToolBar* bar = w.findChild<QToolBar*>(u"explorerCommands"_s);
        int before = -1;
        for(int width = 1920; width >= 760; width -= width > fineDownTo ? 1 : kStep) {
            w.resize(width, 642);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
            QCoreApplication::processEvents();
            const QString at = u"%1 px: "_s.arg(width);
            QList<QAbstractButton*> visible = visibleButtons(w);
            int leftmost = bar->width(), rightmost = 0, last = -1;
            const bool rtl = w.layoutDirection() == Qt::RightToLeft;
            for(auto* b : std::as_const(visible)) {
                const QRect r(b->mapTo(bar, QPoint()), b->size());
                if(b->objectName() == u"qt_toolbar_ext_button"_s) return at + u"the overflow button of Qt is up"_s;
                if(!bar->rect().contains(r)) return at + b->objectName() + u" leaves the bar"_s;
                if(r.left() <= last) return at + b->objectName() + u" overlaps the previous button"_s;
                const auto* tool = qobject_cast<QToolButton*>(b);
                if(!(tool && tool->toolButtonStyle() == Qt::ToolButtonIconOnly) && b->width() < b->sizeHint().width()) return at + b->objectName() + u" is cut (%1 of %2 px)"_s.arg(b->width()).arg(b->sizeHint().width());
                last = r.right();
                if(b->objectName() != u"explorerDetails"_s) { leftmost = qMin(leftmost, r.left()); rightmost = qMax(rightmost, r.right()); }
            }
            const QRect details(btn(w, "explorerDetails")->mapTo(bar, QPoint()), btn(w, "explorerDetails")->size());
            const int room = rtl ? leftmost - details.right() - 1 : details.left() - rightmost - 1;
            QStringList menu = menuTexts(w);
            if(menu.removeDuplicates() > 0) return at + u"a row is twice in the menu"_s;
            int onBar = 0;
            QAbstractButton* next = nullptr;   // the first of the group that is not on the bar: the next one to come back
            bool any = false;
            for(const char* n : kExtras) {
                QAbstractButton* b = abtn(w, n);
                const bool inMenu = menu.contains(b->text());
                if(b->isVisibleTo(bar)) { ++onBar; any = true; if(inMenu) return at + b->text() + u" is on the bar and in the menu"_s; }
                else if(inMenu && !next) next = b;
            }
            if(before >= 0 && onBar < before && width < fineDownTo) { fineDownTo = width; width += kStep; continue; }   // left somewhere in the last step: look at each px of it
            if(before >= 0 && onBar > before) return at + u"more buttons than on a wider bar"_s;
            before = onBar;
            if(!next) continue;
            const int need = qMax(next->minimumWidth(), next->sizeHint().width()) + (any ? 0 : 5);   // with its divider when it would be the first
            if(room >= need) return at + next->text() + u" fits (%1 px free, it needs %2) and is in the menu"_s.arg(room).arg(need);
        }
        return {};
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fx_.isValid());
        // wave 37: a fake desktop with a fake tool, so "Definir como fundo de tela" does not depend on the machine running the test (nothing is ever started)
        QVERIFY(tools_.isValid());
        { QFile f(tools_.filePath(u"gsettings"_s)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("#!/bin/sh\n"); f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); }
        auto& seams = ExplorerWallpaper::seams();
        seams.programDirectory = tools_.path(); seams.environmentSet = true; seams.environment = {u"X-Cinnamon"_s, u"cinnamon"_s};
        seams.schemasSet = true; seams.schemas = {{u"org.cinnamon.desktop.background"_s, {u"picture-uri"_s, u"picture-options"_s}}};
        qputenv("PATH", QByteArray(tools_.path().toUtf8() + ':' + qgetenv("PATH")));
        for(const char* n : {"gnome-disk-image-mounter", "file-roller"}) {   // whatever the machine has
            QFile f(tools_.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("#!/bin/sh\n");
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }
        QDir().mkdir(fx_.filePath(u"pasta"_s));
        QFile t(fx_.filePath(u"nota.txt"_s)); QVERIFY(t.open(QIODevice::WriteOnly)); t.write("hello"); t.close();
        QImage im(8, 8, QImage::Format_RGB32); im.fill(Qt::red);
        QVERIFY(im.save(fx_.filePath(u"foto.png"_s)));
        QVERIFY(im.save(fx_.filePath(u"foto2.png"_s)));
        QFile z(fx_.filePath(u"arq.zip"_s)); QVERIFY(z.open(QIODevice::WriteOnly));
        z.write(QByteArray("PK\x05\x06", 4) + QByteArray(18, '\0')); z.close();   // an empty zip archive: the end-of-central-directory record
    }
    void cleanupTestCase() { QDir(fx_.path() + u"-kinds"_s).removeRecursively(); }
    void cleanup() { QApplication::setPalette(paletteFor(false)); }

    void aPlainFolderHasTheStandardBarAndNothingExtra() {
        auto w = open(fx_.path());
        for(const char* n : {"explorerNew", "explorerCut", "explorerCopy", "explorerPaste", "explorerRename", "explorerShare", "explorerDelete", "explorerSort", "explorerView",
                             "explorerMore", "explorerDetails"})
            QVERIFY2(shown(*w, n), n);
        for(const char* n : {"explorerEmptyTrash", "explorerRestoreAll", "explorerRestoreSelected", "explorerSetBackground", "explorerRotateLeft", "explorerRotateRight", "explorerExtractAll", "explorerFilter"})
            QVERIFY2(!shown(*w, n), n);
        QVERIFY(!btn(*w, "explorerCut")->isEnabled() && !btn(*w, "explorerCopy")->isEnabled() && !btn(*w, "explorerRename")->isEnabled() && !btn(*w, "explorerDelete")->isEnabled());
        QVERIFY(btn(*w, "explorerNew")->isEnabled() && btn(*w, "explorerSort")->isEnabled());
        shot(*w, u"folder-none"_s);
    }
    void anImageGetsDefinirComoFundoAndGirar() {
        for(bool dark : {false, true}) {
            auto w = open(fx_.path(), dark, 1440);   // the extras need room (the VM shows them at 1440; they go to "···" below ~1200 px)
            select(*w, {u"foto.png"_s});
            QVERIFY(shown(*w, "explorerSetBackground") && shown(*w, "explorerRotateLeft"));
            QVERIFY(!shown(*w, "explorerExtractAll"));
            {   // the measured order (comum/imagem): Definir, Girar para a esquerda, Girar para a direita, ···
                const QList<QAbstractButton*> bar = visibleButtons(*w);
                const auto at = [&](const char* n) { return bar.indexOf(abtn(*w, n)); };
                QVERIFY(shown(*w, "explorerRotateRight"));
                QCOMPARE(at("explorerRotateLeft"), at("explorerSetBackground") + 1);
                QCOMPARE(at("explorerRotateRight"), at("explorerRotateLeft") + 1);
                QCOMPARE(at("explorerMore"), at("explorerRotateRight") + 1);
                QVERIFY(btn(*w, "explorerRotateRight")->isEnabled());
                QCOMPARE(btn(*w, "explorerRotateRight")->toolTip(), u"Girar para a direita"_s);
                QCOMPARE(btn(*w, "explorerRotateRight")->accessibleName(), u"Girar para a direita"_s);
                QVERIFY(!menuTexts(*w).contains(u"Girar para a direita"_s));   // one place at a time
            }
            QVERIFY(btn(*w, "explorerSetBackground")->isEnabled() && btn(*w, "explorerRotateLeft")->isEnabled());   // wave 37: real actions (docs/fidelity/image-actions.md)
            QVERIFY(!btn(*w, "explorerSetBackground")->toolTip().contains(u"indisponível"_s) && !btn(*w, "explorerRotateLeft")->toolTip().contains(u"indisponível"_s));
            QVERIFY(btn(*w, "explorerCut")->isEnabled() && btn(*w, "explorerCopy")->isEnabled() && btn(*w, "explorerDelete")->isEnabled());
            shot(*w, dark ? u"image-dark"_s : u"image-light"_s);
            select(*w, {u"nota.txt"_s});
            QVERIFY(!shown(*w, "explorerSetBackground") && !shown(*w, "explorerRotateLeft"));
            select(*w, {u"foto.png"_s, u"foto2.png"_s});
            QVERIFY(shown(*w, "explorerSetBackground") && shown(*w, "explorerRotateLeft"));
            QVERIFY(!btn(*w, "explorerSetBackground")->isEnabled() && btn(*w, "explorerRotateLeft")->isEnabled());   // the matrix keeps both on for several pictures; this app sets ONE as the background
            select(*w, {u"foto.png"_s, u"nota.txt"_s});
            QVERIFY(!shown(*w, "explorerSetBackground"));   // one picture and one text file: not all images
        }
    }
    void aZipGetsExtrairTudoAndAFolderDimsCompartilhar() {
        auto w = open(fx_.path(), false, 1440);
        select(*w, {u"arq.zip"_s});
        QVERIFY(shown(*w, "explorerExtractAll"));
        QVERIFY(!shown(*w, "explorerSetBackground"));
        select(*w, {u"pasta"_s});
        QVERIFY(!shown(*w, "explorerExtractAll"));
        QVERIFY(!btn(*w, "explorerShare")->isEnabled());
        QVERIFY(btn(*w, "explorerRename")->isEnabled());
    }
    void homeHasFiltroAndEverythingElseDimmed() {
        auto w = open(u"home:///"_s);
        QVERIFY(shown(*w, "explorerFilter"));
        for(const char* n : {"explorerNew", "explorerCut", "explorerCopy", "explorerPaste", "explorerRename", "explorerShare", "explorerDelete", "explorerSort"})
            QVERIFY2(!btn(*w, n)->isEnabled(), n);
        QVERIFY(btn(*w, "explorerView")->isEnabled());
        shot(*w, u"home"_s);
        w->chdir(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData()));   // back to a folder: Filter leaves, New and Sort come back
        QTRY_VERIFY(!shown(*w, "explorerFilter"));
        QTRY_VERIFY(btn(*w, "explorerNew")->isEnabled() && btn(*w, "explorerSort")->isEnabled());
    }
    void thisComputerHasOnlySortViewAndMore() {
        auto w = open(u"computer:///"_s);
        QVERIFY(shown(*w, "explorerSort") && shown(*w, "explorerView") && shown(*w, "explorerMore"));
        for(const char* n : {"explorerNew", "explorerCut", "explorerPaste", "explorerShare", "explorerDelete"}) QVERIFY2(!btn(*w, n)->isEnabled(), n);
        QVERIFY(btn(*w, "explorerSort")->isEnabled());
        for(const char* n : {"explorerEmptyTrash", "explorerFilter", "explorerSetBackground"}) QVERIFY2(!shown(*w, n), n);
        shot(*w, u"computer"_s);
    }
    void theBarIsNeverRebuiltAndKeepsFocus() {
        auto w = open(fx_.path(), false, 1440);
        w->activateWindow();
        QTRY_VERIFY(w->isActiveWindow());
        const QList<QToolButton*> before = w->findChildren<QToolButton*>(QString(), Qt::FindChildrenRecursively);
        QToolButton* copy = btn(*w, "explorerCopy");
        QToolButton* cut = btn(*w, "explorerCut");
        select(*w, {u"nota.txt"_s});
        cut->setFocus(Qt::TabFocusReason);
        QVERIFY(cut->hasFocus());
        select(*w, {u"foto.png"_s});
        QVERIFY(shown(*w, "explorerSetBackground"));
        QCOMPARE(w->findChildren<QToolButton*>().size(), before.size());   // nothing was created or deleted by the new selection
        QCOMPARE(btn(*w, "explorerCopy"), copy);
        QVERIFY2(cut->hasFocus() || w->focusWidget() == cut, "focus stays on the button");
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(!btn(*w, "explorerNew")->isEnabled());
        w->chdir(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData()));
        QTRY_VERIFY(btn(*w, "explorerNew")->isEnabled());
        QCOMPARE(w->findChildren<QToolButton*>().size(), before.size());
        QCOMPARE(btn(*w, "explorerCopy"), copy);
    }
    void tabOrderOfTheVisibleButtonsIsTheOrderOnTheBar() {
        auto w = open(fx_.path());
        select(*w, {u"foto.png"_s});
        const QList<QAbstractButton*> visible = visibleButtons(*w);
        QVERIFY(visible.size() >= 11);
        // walk the focus chain from the first visible button: the visible command buttons come in the order of their x
        QList<QAbstractButton*> chain;
        QWidget* start = visible.first();
        QWidget* cur = start;
        for(int i = 0; i < 400; ++i) {
            if(auto* b = qobject_cast<QAbstractButton*>(cur); b && visible.contains(b) && !chain.contains(b)) chain << b;
            cur = cur->nextInFocusChain();
            if(cur == start) break;
        }
        QStringList want, got;
        for(auto* b : visible) if(b->focusPolicy() != Qt::NoFocus) want << b->objectName();
        for(auto* b : chain) if(b->focusPolicy() != Qt::NoFocus) got << b->objectName();
        QCOMPARE(got, want);
    }
    void noOverlapAndEverythingInsideTheBar_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QStringList>("selection");
        for(int width : {760, 900, 1104, 1440})
            for(bool dark : {false, true}) {
                QTest::newRow(qPrintable(u"none-%1-%2"_s.arg(width).arg(dark ? u"dark"_s : u"light"_s))) << width << dark << QStringList();
                QTest::newRow(qPrintable(u"image-%1-%2"_s.arg(width).arg(dark ? u"dark"_s : u"light"_s))) << width << dark << QStringList{u"foto.png"_s};
                QTest::newRow(qPrintable(u"zip-%1-%2"_s.arg(width).arg(dark ? u"dark"_s : u"light"_s))) << width << dark << QStringList{u"arq.zip"_s};
            }
    }
    void noOverlapAndEverythingInsideTheBar() {
        QFETCH(int, width);
        QFETCH(bool, dark);
        QFETCH(QStringList, selection);
        auto w = open(fx_.path(), dark, width);
        if(!selection.isEmpty()) select(*w, selection);
        QToolBar* bar = w->findChild<QToolBar*>(u"explorerCommands"_s);
        const QList<QAbstractButton*> visible = visibleButtons(*w);
        QRect previous;
        for(auto* b : visible) {
            const QRect r(b->mapTo(bar, QPoint()), b->size());
            QVERIFY2(bar->rect().contains(r), qPrintable(b->objectName() + u" leaves the bar"_s));
            if(!previous.isNull()) QVERIFY2(r.left() > previous.right() - 0, qPrintable(b->objectName() + u" overlaps the previous button"_s));
            previous = r;
        }
        shot(*w, u"n-"_s + QString::number(width) + (dark ? u"-dark-"_s : u"-light-"_s) + (selection.isEmpty() ? u"none"_s : selection.first()));
    }
    void aNarrowWindowSendsTheExtrasToTheMoreMenuInTheMeasuredOrder() {
        auto w = open(fx_.path(), false, 760);
        select(*w, {u"foto.png"_s});
        QVERIFY(!shown(*w, "explorerSetBackground") && !shown(*w, "explorerRotateLeft"));   // 760 px: no room for 194 + 165 px
        QVERIFY(shown(*w, "explorerSort") && shown(*w, "explorerView"));                    // the bar still fits Sort and View
        QVERIFY(!shown(*w, "explorerRotateRight"));
        QStringList texts = menuTexts(*w);
        QVERIFY2(texts.size() >= 3, qPrintable(texts.join(u"|"_s)));
        QVERIFY2(texts[0] == u"Definir como fundo de tela"_s, qPrintable(texts.join(u"|"_s)));
        QCOMPARE(texts[0], u"Definir como fundo de tela"_s);
        QCOMPARE(texts[1], u"Girar para a esquerda"_s);
        QCOMPARE(texts[2], u"Girar para a direita"_s);
        // and wide again: the bar takes them back, the menu lead is gone
        w->resize(1440, 642); QTest::qWait(150);
        QVERIFY(shown(*w, "explorerSetBackground") && shown(*w, "explorerRotateRight"));
        texts = menuTexts(*w);
        QVERIFY2(!texts.contains(u"Definir como fundo de tela"_s) && !texts.contains(u"Girar para a direita"_s), qPrintable(texts.join(u"|"_s)));
    }
    // A button that left the bar is an invisible action, which Qt calls disabled: its row in "···" can be used all the same.
    void whatLeftTheBarCanBeUsedInTheMoreMenu() {
        auto w = open(fx_.path(), false, 760);
        select(*w, {u"foto.png"_s});
        QStringList rows = menuTexts(*w, true);
        for(const QString& t : {u"Definir como fundo de tela"_s, u"Girar para a esquerda"_s, u"Girar para a direita"_s}) QVERIFY2(rows.contains(t), qPrintable(t + u" is dimmed"_s));
        select(*w, {u"foto.png"_s, u"foto2.png"_s});   // and what cannot be done is dimmed there too
        QVERIFY(menuTexts(*w).contains(u"Definir como fundo de tela"_s));
        rows = menuTexts(*w, true);
        QVERIFY(!rows.contains(u"Definir como fundo de tela"_s));
        QVERIFY(rows.contains(u"Girar para a direita"_s));
    }

    // The real bar at every width: nothing overlaps or is cut, Qt's own overflow button never comes up, no command is in two places, and a command is in "···"
    // only when the room left on the bar is too small for its button. With the details pane open and closed (the bar spans the window either way).
    void aCommandIsInTheMoreMenuOnlyWhenItDoesNotFit_data() {
        QTest::addColumn<QStringList>("selection");
        QTest::addColumn<bool>("pane");
        for(bool pane : {false, true}) {
            const char* tag = pane ? "pane open" : "pane closed";
            QTest::addRow("none, %s", tag) << QStringList() << pane;
            QTest::addRow("image, %s", tag) << QStringList{u"foto.png"_s} << pane;
            QTest::addRow("zip, %s", tag) << QStringList{u"arq.zip"_s} << pane;
        }
    }
    void aCommandIsInTheMoreMenuOnlyWhenItDoesNotFit() {
        QFETCH(QStringList, selection);
        QFETCH(bool, pane);
        auto w = open(fx_.path(), false, 1920);
        if(btn(*w, "explorerDetails")->isChecked() != pane) btn(*w, "explorerDetails")->click();
        if(!selection.isEmpty()) select(*w, selection);
        const QString problem = sweep(*w);
        if(btn(*w, "explorerDetails")->isChecked()) btn(*w, "explorerDetails")->click();   // the setting is shared by the windows of the process
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
    }
    // One row per kind of file, as measured (commandbar-wide.json), in the real window with room for everything: nothing of it in "···".
    void everyKindOfFileHasItsCommandsOnTheBar_data() {
        QTest::addColumn<QStringList>("selection"); QTest::addColumn<QStringList>("commands");
        const QString bg = u"Definir como fundo de tela"_s, left = u"Girar para a esquerda"_s, right = u"Girar para a direita"_s, all = u"Extrair tudo"_s, mount = u"Montar"_s;
        const auto row = [](const QStringList& s, const QStringList& c) { QTest::newRow(qPrintable(s.join(u'+'))) << s << c; };
        for(const char* n : {"foto.png", "foto.jpg", "foto.bmp"}) row({QString::fromLatin1(n)}, {bg, left, right});
        row({u"foto.png"_s, u"foto.jpg"_s}, {bg, left, right});
        row({u"foto.png"_s, u"anim.gif"_s}, {bg, left, right});
        for(const char* n : {"anim.gif", "foto.webp"}) row({QString::fromLatin1(n)}, {bg});
        for(const char* n : {"vetor.svg", "icone.ico", "prog.exe", "fonte.ttf", "doc.pdf", "nota.txt", "som.mp3", "filme.mp4", "pasta"}) row({QString::fromLatin1(n)}, {});
        for(const char* n : {"arq.zip", "arq.7z", "arq.rar", "arq.tar.gz"}) row({QString::fromLatin1(n)}, {all});
        row({u"arq.zip"_s, u"arq.7z"_s}, {all});
        row({u"arq.zip"_s, u"nota.txt"_s}, {});
        row({u"foto.png"_s, u"nota.txt"_s}, {});
        row({u"disco.iso"_s}, {mount});
        row({u"disco.iso"_s, u"nota.txt"_s}, {});
    }
    void everyKindOfFileHasItsCommandsOnTheBar() {
        QFETCH(QStringList, selection); QFETCH(QStringList, commands);
        auto w = open(kinds(), false, 1920);
        select(*w, selection);
        QStringList got;
        bool after = false;
        for(auto* b : visibleButtons(*w)) {
            if(b->objectName() == u"explorerMore"_s) break;
            if(after) got << b->text();
            if(b->objectName() == u"explorerView"_s) after = true;
        }
        QCOMPARE(got, commands);
        const QStringList menu = menuTexts(*w);
        for(const QString& c : commands) QVERIFY2(!menu.contains(c), qPrintable(c));
    }
    // A real click with fake programs: Montar hands the image to the mounter, Extrair tudo each archive to the archiver, into a new folder named after it.
    void montarAndExtrairTudoRunTheirPrograms() {
        const QString log = tools_.filePath(u"calls.log"_s);
        for(const char* n : {"gnome-disk-image-mounter", "file-roller"}) {
            QFile f(tools_.filePath(QString::fromLatin1(n)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(u"#!/bin/sh\necho \"%1 $*\" >> '%2'\n"_s.arg(QString::fromLatin1(n), log).toUtf8());
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }
        const auto calls = [&] { QFile f(log); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts) : QStringList(); };
        const auto click = [&](MainWindow& w, const char* name) { auto* b = btn(w, name); QTest::mouseClick(w.windowHandle(), Qt::LeftButton, {}, b->mapTo(&w, b->rect().center())); };
        auto w = open(kinds(), false, 1920);
        select(*w, {u"disco.iso"_s});
        QVERIFY(btn(*w, "explorerMount")->isEnabled());
        click(*w, "explorerMount");
        QTRY_COMPARE_WITH_TIMEOUT(calls(), QStringList{u"gnome-disk-image-mounter "_s + kinds() + u"/disco.iso"_s}, 5000);
        select(*w, {u"arq.zip"_s, u"arq.tar.gz"_s});
        QVERIFY2(btn(*w, "explorerExtractAll")->isEnabled(), qPrintable(btn(*w, "explorerExtractAll")->toolTip()));
        click(*w, "explorerExtractAll");
        QTRY_COMPARE_WITH_TIMEOUT(calls().size(), 3, 5000);
        const QString all = calls().join(u'\n');
        QVERIFY2(all.contains(u"/arq.zip"_s) && all.contains(u"/arq.tar.gz"_s), qPrintable(all));
        QVERIFY(QFileInfo(kinds() + u"/arq"_s).isDir() && QFileInfo(kinds() + u"/arq (1)"_s).isDir() && !QFileInfo::exists(kinds() + u"/arq.tar"_s));
    }
    // The table of docs/fidelity/commandbar-by-folder.md, read from the real window (COMMANDBAR_AUDIT=<file>): per kind of selection and place, what the bar shows
    // after View, what a narrower bar moved to "···" and the px left before Details.
    void auditOfTheRealBar() {
        const QString out = qEnvironmentVariable("COMMANDBAR_AUDIT");
        if(out.isEmpty()) QSKIP("only on request: COMMANDBAR_AUDIT=<file>");
        QFile f(out);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        struct Row { QString place, uri; QStringList names; };
        QList<Row> rows;
        for(const QStringList& s : {QStringList{}, {u"foto.png"_s}, {u"foto.png"_s, u"foto.jpg"_s}, {u"foto.png"_s, u"nota.txt"_s}, {u"anim.gif"_s}, {u"vetor.svg"_s}, {u"icone.ico"_s}, {u"arq.zip"_s}, {u"arq.zip"_s, u"arq.7z"_s}, {u"arq.7z"_s},
                                    {u"arq.tar.gz"_s}, {u"arq.rar"_s}, {u"disco.iso"_s}, {u"prog.exe"_s}, {u"fonte.ttf"_s}, {u"doc.pdf"_s}, {u"doc.docx"_s}, {u"som.mp3"_s}, {u"filme.mp4"_s}, {u"pasta"_s},
                                    {u"doc.pdf"_s, u"som.mp3"_s, u"pasta"_s}}) rows << Row{u"folder"_s, kinds(), s};
        rows << Row{u"This PC"_s, u"computer:///"_s, {}} << Row{u"Home"_s, u"home:///"_s, {}} << Row{u"search"_s, kinds(), {u"foto.png"_s}};
        for(const Row& r : std::as_const(rows)) {
            auto w = open(r.uri, false, 1920);
            QToolBar* bar = w->findChild<QToolBar*>(u"explorerCommands"_s);
            if(r.place == u"search"_s) { w->findChild<QLineEdit*>(u"explorerSearch"_s)->setText(u"foto"_s); QTest::qWait(1500); }
            if(!r.names.isEmpty()) select(*w, r.names);
            for(const bool pane : {false, true}) {
                if(btn(*w, "explorerDetails")->isChecked() != pane) { btn(*w, "explorerDetails")->click(); QTest::qWait(50); }
                for(const int width : {800, 900, 1000, 1100, 1200, 1280, 1366, 1440, 1600, 1920}) {
                    w->resize(width, 642);
                    QTest::qWait(20);
                    QStringList onBar, menu = menuTexts(*w).mid(0, 6);
                    int right = 0;
                    bool after = false;
                    for(auto* b : visibleButtons(*w)) {
                        if(b->objectName() == u"explorerDetails"_s) break;
                        right = b->mapTo(bar, QPoint()).x() + b->width();
                        if(after && b->objectName() != u"explorerMore"_s) onBar << b->text() + (b->isEnabled() ? QString() : u" (dimmed)"_s);
                        if(b->objectName() == u"explorerView"_s) after = true;
                    }
                    const int room = btn(*w, "explorerDetails")->mapTo(bar, QPoint()).x() - right;
                    f.write((QStringList{r.place, r.names.join(u'+'), pane ? u"open"_s : u"closed"_s, QString::number(width), onBar.join(u", "_s), menu.join(u", "_s), QString::number(room)}.join(u'\t') + u'\n').toUtf8());
                }
            }
            if(btn(*w, "explorerDetails")->isChecked()) btn(*w, "explorerDetails")->click();
        }
    }
    // The labels of a long language, and of a short one: the measured pt-BR widths must not hold back room (or cut a label) there.
    void theBarFollowsTheLengthOfTheLabels_data() {
        QTest::addColumn<QString>("language");
        for(const char* l : {"en", "de", "ru", "ar"}) QTest::newRow(l) << QString::fromLatin1(l);
    }
    void theBarFollowsTheLengthOfTheLabels() {
        QFETCH(QString, language);
        QTranslator t;
        QVERIFY(t.load(QStringLiteral(COMMANDBAR_QM_DIR "/pcmanfm-qt_%1.qm").arg(language)));
        QCoreApplication::installTranslator(&t);   // (~QTranslator takes it out again)
        if(language == u"ar"_s) QApplication::setLayoutDirection(Qt::RightToLeft);
        const auto undo = qScopeGuard([] { QApplication::setLayoutDirection(Qt::LeftToRight); });
        auto w = open(fx_.path(), false, 1920);
        QStringList problems;
        for(const QStringList& s : {QStringList(), QStringList{u"foto.png"_s}, QStringList{u"arq.zip"_s}}) {
            if(!s.isEmpty()) select(*w, s);
            if(language != u"ar"_s) for(auto* b : visibleButtons(*w)) {   // no translated label holds more room than it needs ("···" has a fixed width)
                const auto* tool = qobject_cast<QToolButton*>(b);
                if(!tool || tool->toolButtonStyle() == Qt::ToolButtonIconOnly || b->objectName() == u"explorerMore"_s) continue;
                if(b->width() > b->sizeHint().width()) problems << b->text() + u" is %1 px wide and needs %2"_s.arg(b->width()).arg(b->sizeHint().width());
            }
            if(s.value(0) == u"foto.png"_s) QVERIFY2(btn(*w, "explorerRotateRight")->text() != u"Girar para a direita"_s, "the catalogue is not in use");
            const QString p = sweep(*w);
            if(!p.isEmpty()) problems << s.value(0) + u": "_s + p;
            if(!s.isEmpty()) shot(*w, u"lang-"_s + language + u'-' + s.first());
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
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
    app.settings().load(u"commandbar-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CommandBarTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_commandbar.moc"
