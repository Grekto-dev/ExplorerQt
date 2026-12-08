// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Typing a letter in a folder: select the first item that starts with it, the same letter again goes to the next, different letters typed less than
// 1 s apart make a prefix, and the filter bar is not opened by typing (the "Show/Focus Filter Bar" item and Ctrl+E still filter). Real MainWindow, real lists.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"

#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractItemView>
#include <QAction>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QScopeGuard>
#include <QTextEdit>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
struct Fixture {
    QTemporaryDir dir{QDir::tempPath() + u"/ta-XXXXXX"_s};
    QStringList files{u"alpha.txt"_s, u"Apple.txt"_s, u"avocado.txt"_s, u"banana.txt"_s, u"bar.txt"_s, u"Éclair.txt"_s, u"echo.txt"_s, u"zeta.txt"_s};
    QStringList folders{u"Aardvark"_s, u"sub"_s};
    bool make() {
        if(!dir.isValid()) return false;
        for(const QString& f : std::as_const(files)) { QFile x(dir.filePath(f)); if(!x.open(QIODevice::WriteOnly)) return false; }
        for(const QString& d : std::as_const(folders)) if(!QDir().mkpath(dir.filePath(d))) return false;
        return true;
    }
};
}

class TypeAheadTest : public QObject {
    Q_OBJECT

    struct Win {
        std::unique_ptr<MainWindow> window;
        TabPage* page = nullptr;
        QAbstractItemView* cv = nullptr;
    };

    Win open(const QString& path, int expectedRows, Fm::FolderView::ViewMode mode = Fm::FolderView::DetailedListMode) {
        Win w;
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath(path.toUtf8().constData())));
        w.window->resize(1104, 642);
        w.page = w.window->currentPage();
        w.page->setViewMode(mode);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        w.cv = w.page->folderView()->childView();
        for(int i = 0; i < 250 && w.cv->model()->rowCount() != expectedRows; ++i) QTest::qWait(20);
        for(int i = 0; i < 100 && !w.window->isActiveWindow(); ++i) QTest::qWait(20);
        w.cv->setFocus();
        return w;
    }
    static QStringList order(const Win& w) {
        QStringList out;
        for(int r = 0; r < w.cv->model()->rowCount(); ++r) out << w.cv->model()->index(r, 0).data(Qt::DisplayRole).toString();
        return out;
    }
    static QString currentName(const Win& w) { return w.cv->currentIndex().isValid() ? w.cv->currentIndex().data(Qt::DisplayRole).toString() : QString(); }
    // names of the rows (column 0) that are selected
    static QStringList selectedNames(const Win& w) {
        QStringList out;
        for(int r = 0; r < w.cv->model()->rowCount(); ++r) {
            if(w.cv->selectionModel()->isRowSelected(r, QModelIndex()) || w.cv->selectionModel()->isSelected(w.cv->model()->index(r, 0))) out << w.cv->model()->index(r, 0).data(Qt::DisplayRole).toString();
        }
        return out;
    }
    static QStringList startingWith(const Win& w, const QString& prefix) {
        QStringList out;
        for(const QString& n : order(w)) if(n.startsWith(prefix, Qt::CaseInsensitive)) out << n;
        return out;
    }
    static void typeText(const Win& w, const QString& text) {
        for(const QChar c : text) {
            if(c.unicode() < 0x80) { QTest::keyClicks(w.cv, QString(c)); continue; }
            QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));   // keyClick() cannot send non-ASCII text
            QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(c));
            QApplication::sendEvent(w.cv, &press); QApplication::sendEvent(w.cv, &release);
        }
    }
    static void waitSearchOver() { QTest::qWait(1100); }

private Q_SLOTS:
    void typingALetterDoesNotOpenTheFilterBar() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv); QCOMPARE(w.cv->model()->rowCount(), 10);
        typeText(w, u"a"_s);
        QTest::qWait(60);
        QVERIFY(!w.page->isFilterBarVisible());
        QVERIFY(w.page->getFilterStr().isEmpty());
        QCOMPARE(w.cv->model()->rowCount(), 10);
        QVERIFY(w.window->findChildren<QLineEdit*>().size() > 0);
        QVERIFY(!qobject_cast<QLineEdit*>(QApplication::focusWidget()));
        typeText(w, u"b"_s);
        QTest::qWait(60);
        QVERIFY(!w.page->isFilterBarVisible());
        QCOMPARE(w.cv->model()->rowCount(), 10);
    }

    void theSameLetterCyclesThroughTheItemsAndWrapsToTheFirst_data() {
        QTest::addColumn<int>("mode");
        QTest::newRow("details") << int(Fm::FolderView::DetailedListMode);
        QTest::newRow("icons") << int(Fm::FolderView::IconMode);
        QTest::newRow("list") << int(Fm::FolderView::CompactMode);
        QTest::newRow("thumbnails") << int(Fm::FolderView::ThumbnailMode);
    }
    void theSameLetterCyclesThroughTheItemsAndWrapsToTheFirst() {
        QFETCH(int, mode);
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10, Fm::FolderView::ViewMode(mode));
        QVERIFY(w.cv); QCOMPARE(w.cv->model()->rowCount(), 10);
        const QStringList a = startingWith(w, u"a"_s);
        QCOMPARE(a.size(), 4);   // Aardvark, alpha, Apple, avocado in the order the list shows them
        for(int round = 0; round < 2; ++round) {
            for(int i = 0; i < a.size(); ++i) {
                typeText(w, u"a"_s);
                QCOMPARE(currentName(w), a.at(i));
                QCOMPARE(selectedNames(w), QStringList{a.at(i)});
                QVERIFY(w.cv->visualRect(w.cv->currentIndex()).isValid());
            }
        }
        // a letter with a single item stays on it
        waitSearchOver();
        typeText(w, u"z"_s); QCOMPARE(currentName(w), u"zeta.txt"_s);
        typeText(w, u"z"_s); QCOMPARE(currentName(w), u"zeta.txt"_s);
        QVERIFY(!w.page->isFilterBarVisible());
    }

    void differentLettersWithinASecondFormAPrefix() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        typeText(w, u"b"_s); QCOMPARE(currentName(w), startingWith(w, u"b"_s).first());
        typeText(w, u"a"_s); QCOMPARE(currentName(w), u"banana.txt"_s);
        typeText(w, u"r"_s); QCOMPARE(currentName(w), u"bar.txt"_s);
        QCOMPARE(selectedNames(w), QStringList{u"bar.txt"_s});
        // the prefix skips the earlier items that start with the first letters only
        waitSearchOver();
        typeText(w, u"al"_s); QCOMPARE(currentName(w), u"alpha.txt"_s);
        typeText(w, u"p"_s);   // "alp"
        QCOMPARE(currentName(w), u"alpha.txt"_s);
        QVERIFY(!w.page->isFilterBarVisible());
    }

    void thePrefixStartsOverAfterASecondWithoutTyping() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        typeText(w, u"b"_s); QCOMPARE(currentName(w), u"banana.txt"_s);
        waitSearchOver();
        typeText(w, u"z"_s);   // not "bz" (that matches nothing and would stay on banana)
        QCOMPARE(currentName(w), u"zeta.txt"_s);
        waitSearchOver();
        typeText(w, u"a"_s);   // not "za"
        QCOMPARE(currentName(w), startingWith(w, u"a"_s).first());
        // and the cycle starts over too: 'a' after a pause is the FIRST item that starts with it, not the next one
        typeText(w, u"a"_s); QCOMPARE(currentName(w), startingWith(w, u"a"_s).at(1));
        waitSearchOver();
        typeText(w, u"a"_s); QCOMPARE(currentName(w), startingWith(w, u"a"_s).first());
    }

    void upperCaseAndAccentsAreIgnored() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        const QStringList e = startingWith(w, u"e"_s) + startingWith(w, u"é"_s);
        QCOMPARE(e.size(), 2);   // Éclair.txt and echo.txt: "é" and "e" are the same letter (Qt's case-insensitive startsWith does not fold accents)
        const QStringList both = QStringList{u"Éclair.txt"_s, u"echo.txt"_s};
        for(const QString& typed : {u"e"_s, u"E"_s, u"é"_s, u"É"_s}) {
            waitSearchOver();
            typeText(w, typed);
            QVERIFY2(both.contains(currentName(w)), qPrintable(typed + u" -> "_s + currentName(w)));
            const QString first = currentName(w);
            typeText(w, typed);   // the same letter: the other one
            QVERIFY2(both.contains(currentName(w)) && currentName(w) != first, qPrintable(typed));
            typeText(w, typed);   // and back
            QCOMPARE(currentName(w), first);
        }
        waitSearchOver();
        typeText(w, u"A"_s);
        QCOMPARE(currentName(w), startingWith(w, u"a"_s).first());
        waitSearchOver();
        typeText(w, u"ec"_s);   // an accented item matches an unaccented prefix
        QCOMPARE(currentName(w), u"echo.txt"_s);
        waitSearchOver();
        typeText(w, u"éc"_s);
        QCOMPARE(currentName(w), u"echo.txt"_s);
    }

    void aLetterNothingStartsWithChangesNothing() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        typeText(w, u"b"_s);
        QTest::qWait(150);   // the list applies its own selection from queued timers
        const QString before = currentName(w);
        const QStringList sel = selectedNames(w);
        QVERIFY(!sel.isEmpty());
        waitSearchOver();
        typeText(w, u"q"_s);
        QCOMPARE(currentName(w), before);
        QCOMPARE(selectedNames(w), sel);
        QVERIFY(!w.page->isFilterBarVisible());
        QCOMPARE(w.cv->model()->rowCount(), 10);
        QCOMPARE(w.page->path().toString().get() == nullptr, false);   // still in the same folder, nothing opened
        QCOMPARE(QString::fromUtf8(w.page->path().toString().get()), QString::fromUtf8(Fm::FilePath::fromLocalPath(fx.dir.path().toUtf8().constData()).toString().get()));
    }

    void backspaceStillGoesUp() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.filePath(u"sub"_s), 0);
        QVERIFY(w.cv);
        QTest::keyClick(w.cv, Qt::Key_Backspace);
        QTRY_VERIFY(w.page->path() == Fm::FilePath::fromLocalPath(fx.dir.path().toUtf8().constData()));
        QVERIFY(!w.page->isFilterBarVisible());
    }

    void theFilterMenuItemStillOpensAndFocusesTheFilterBar() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        auto* act = w.window->findChild<QAction*>(u"actionShowFilter"_s);
        QVERIFY(act);
        QVERIFY(!w.page->isFilterBarVisible());
        act->trigger();   // "Show/Focus Filter Bar"
        QTRY_VERIFY(w.page->isFilterBarVisible());
        auto* edit = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        QVERIFY(edit);
        QTest::keyClicks(edit, u"ban"_s);
        QTRY_COMPARE(w.cv->model()->rowCount(), 1);
        QCOMPARE(w.page->getFilterStr(), u"ban"_s);
    }

    void ctrlEStillFiltersByNameInTheToolbarBox() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        auto* search = w.window->findChild<QLineEdit*>(u"explorerSearch"_s);
        QVERIFY(search);
        QTest::keyClick(w.window.get(), Qt::Key_E, Qt::ControlModifier);
        QTRY_VERIFY(search->hasFocus());
        QTest::keyClicks(search, u"ban"_s);
        QTRY_COMPARE(w.cv->model()->rowCount(), 1);
        QVERIFY(!w.page->isFilterBarVisible());
    }

    void thePermanentFilterBarStillFiltersAndTheViewStillSearches() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        auto* act = w.window->findChild<QAction*>(u"actionFilter"_s);
        QVERIFY(act);
        act->trigger();   // "Permanent filter bar"
        const auto restore = qScopeGuard([act] { if(act->isChecked()) act->trigger(); });
        QTRY_VERIFY(w.page->isFilterBarVisible());
        w.window->activateWindow();
        QTRY_VERIFY(w.window->isActiveWindow());
        w.window->findChild<QAction*>(u"actionShowFilter"_s)->trigger();
        auto* edit = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        QVERIFY(edit);
        QTest::keyClicks(edit, u"ban"_s);
        QTRY_COMPARE(w.cv->model()->rowCount(), 1);
        edit->clear();
        QTRY_COMPARE(w.cv->model()->rowCount(), 10);
        // focus in the view: typing goes to the list, not to the bar
        w.cv->setFocus();
        typeText(w, u"z"_s);
        QCOMPARE(currentName(w), u"zeta.txt"_s);
        QVERIFY(w.page->getFilterStr().isEmpty());
        QCOMPARE(w.cv->model()->rowCount(), 10);
    }

    void shortcutsAndNavigationKeysAreNotSwallowed() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        w.cv->setCurrentIndex(w.cv->model()->index(2, 0));
        QTest::keyClick(w.cv, Qt::Key_Down);
        QCOMPARE(w.cv->currentIndex().row(), 3);
        QTest::keyClick(w.cv, Qt::Key_A, Qt::ControlModifier);   // select all
        QTRY_COMPARE(selectedNames(w).size(), 10);
        // Space with no search going on selects the current item, as before
        w.cv->setCurrentIndex(w.cv->model()->index(5, 0));
        w.cv->selectionModel()->clearSelection();
        QTest::keyClick(w.cv, Qt::Key_Space);
        QCOMPARE(selectedNames(w), QStringList{currentName(w)});
        QVERIFY(!w.page->isFilterBarVisible());
    }

    void typingWhileRenamingInlineDoesNotSearch() {
        Fixture fx; QVERIFY(fx.make());
        Win w = open(fx.dir.path(), 10);
        QVERIFY(w.cv);
        const QModelIndex idx = w.cv->model()->index(order(w).indexOf(u"banana.txt"_s), 0);
        w.cv->clearSelection();
        w.cv->setCurrentIndex(idx);
        QTest::qWait(150);
        w.window->findChild<QAction*>(u"actionRename"_s)->trigger();
        QWidget* editor = nullptr;
        for(int i = 0; i < 100 && !editor; ++i) {
            for(QObject* o : w.cv->viewport()->children()) if(qobject_cast<QLineEdit*>(o) || qobject_cast<QTextEdit*>(o)) editor = static_cast<QWidget*>(o);
            if(!editor) QTest::qWait(20);
        }
        QVERIFY(editor);
        // a key that reaches the view while the editor is open (the editor has the focus, this sends it to the view on purpose) is not a search
        QTest::keyClick(w.cv, Qt::Key_Z);
        QCOMPARE(currentName(w), u"banana.txt"_s);
        // and typed in the editor it is text
        QTest::keyClick(editor, Qt::Key_Z);
        QVERIFY(qobject_cast<QLineEdit*>(editor) ? qobject_cast<QLineEdit*>(editor)->text().contains(u'z') : qobject_cast<QTextEdit*>(editor)->toPlainText().contains(u'z'));
        QCOMPARE(currentName(w), u"banana.txt"_s);
        QTest::keyClick(editor, Qt::Key_Escape);
        QVERIFY(QFile::exists(fx.dir.filePath(u"banana.txt"_s)));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    const QByteArray noBus = QByteArray("unix:path=") + QByteArray((config.path() + QStringLiteral("/no-session-bus")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", noBus);
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("ui-test"));
    const auto folderConfig = (config.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    TypeAheadTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_typeahead.moc"
