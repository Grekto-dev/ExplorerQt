// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// One selected file is ONE item: the status bar's "N itens selecionados  <size>", the size, and what Copy / Delete / the page's selectedFiles hand to the
// operations, in every view mode and for every way of selecting (Ctrl+click, Ctrl+A, the model with whole rows). The libfm view returns one entry per
// selected COLUMN of a row in some modes/states (a ListView that selects the whole row of an 8-column model), so a count taken from it is 8x too high.
#include "application.h"
#include "explorerfileprompts.h"
#include "explorerrenameprompts.h"
#include "explorerstyle_nav.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/folderview.h>

#include <QtTest>
#include <QClipboard>
#include <QLabel>
#include <QMimeData>
#include <QTemporaryDir>
#include <csignal>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
constexpr int kFiles = 10;
const QList<int> kPicked = {2, 5, 7};
QString nameOf(int i) { return u"file%1.dat"_s.arg(i, 2, 10, QLatin1Char('0')); }
qint64 sizeOf(int i) { return 1000 + 700 * i; }

// What the user sees in the "N selected" part of the bar.
QString shownSelection(MainWindow& w) {
    auto* label = w.findChild<QLabel*>(u"explorerStatusSelection"_s);
    return label && label->isVisibleTo(&w) ? label->text() : QString();
}
QString expectedSelection(const QList<int>& picked) {
    qint64 sum = 0;
    for(int i : picked) sum += sizeOf(i);
    return explorerStatusSelectionText(int(picked.size()), sum, true);
}
}  // namespace

class SelectionCountTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{u"/dev/shm/sc-XXXXXX"_s};
    struct { QString path() const { return p; } QString filePath(const QString& n) const { return p + u"/"_s + n; } QString p; } fx_;
    int slot_ = 0;
    std::unique_ptr<MainWindow> w_;

    QAbstractItemView* view() { return w_->currentPage()->folderView()->childView(); }
    QModelIndex indexOf(int i) {
        for(int r = 0; r < view()->model()->rowCount(); ++r)
            if(view()->model()->index(r, 0).data().toString() == nameOf(i)) return view()->model()->index(r, 0);
        return {};
    }
    void openIn(const char* mode) {
        w_.reset(new MainWindow(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData())));
        w_->resize(1100, 700); w_->show();
        QVERIFY(QTest::qWaitForWindowExposed(w_.get()));
        QTRY_COMPARE_WITH_TIMEOUT(view()->model()->rowCount(), kFiles, 10000);
        QVERIFY(w_->currentPage()->setExplorerViewMode(mode));
        QTest::qWait(300);
        w_->activateWindow();
        view()->setFocus();
        QTRY_VERIFY(view()->hasFocus());
        view()->selectionModel()->clearSelection();
        QTest::qWait(450);
    }
    // every way the numbers are read: the bar, the page, the paths, Copy and Delete
    void checkAll(const QList<int>& picked, const char* what) {
        const int n = int(picked.size());
        QTRY_COMPARE_WITH_TIMEOUT(shownSelection(*w_), expectedSelection(picked), 5000);
        auto* page = w_->currentPage();
        QCOMPARE_EQ(int(page->selectedFiles().size()), n);
        QCOMPARE_EQ(int(page->selectedFilePaths().size()), n);
        QSet<QString> names;
        for(const auto& f : page->selectedFiles()) names.insert(QString::fromUtf8(f->path().baseName().get()));
        QCOMPARE_EQ(int(names.size()), n);
        // Copy puts one URL per file on the clipboard
        QApplication::clipboard()->clear();
        QVERIFY(QMetaObject::invokeMethod(w_.get(), "on_actionCopy_triggered", Qt::DirectConnection));
        const auto* mime = QApplication::clipboard()->mimeData();
        QVERIFY2(mime, what);
        QCOMPARE_EQ(int(mime->urls().size()), n);
        // Delete hands the operation one path per file (the libfm call is replaced by the hook)
        int deleted = -1;
        ExplorerFilePrompts::setCanTrashHook([](const Fm::FilePath&) { return true; });
        ExplorerFilePrompts::setOperationHook([&deleted](ExplorerFilePrompts::Kind, const Fm::FilePathList& paths) { deleted = int(paths.size()); });
        QVERIFY(QMetaObject::invokeMethod(w_.get(), "on_actionDelete_triggered", Qt::DirectConnection));
        ExplorerFilePrompts::setOperationHook({});
        ExplorerFilePrompts::setCanTrashHook({});
        QCOMPARE_EQ(deleted, n);
    }
    void clickPicked(const char* mode) {
        openIn(mode);
        bool first = true;
        for(int i : kPicked) {
            const QModelIndex idx = indexOf(i);
            QVERIFY(idx.isValid());
            view()->scrollTo(idx);
            QTest::qWait(30);
            QTest::mouseClick(view()->viewport(), Qt::LeftButton, first ? Qt::NoModifier : Qt::ControlModifier, view()->visualRect(idx).center());
            first = false;
        }
        QTest::qWait(450);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setUseTrash(true);        // Delete = "move to the Lixeira" (or the permanent delete where the settings say there is none): no question,
        settings.setConfirmTrash(false);   // and the operation itself is replaced by a hook, so nothing is touched
        settings.setConfirmDelete(false);
    }
    void init() {
        fx_.p = root_.filePath(QString::number(++slot_));
        QVERIFY(QDir().mkpath(fx_.p));
        for(int i = 0; i < kFiles; ++i) {
            QFile f(fx_.filePath(nameOf(i)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(int(sizeOf(i)), 'x'));
        }
    }
    void cleanup() {
        ExplorerFilePrompts::setOperationHook({});
        ExplorerFilePrompts::setCanTrashHook({});
        w_.reset();
    }

    void ctrlClickCountsFilesNotCells_data() {
        QTest::addColumn<QByteArray>("mode");
        for(const char* m : {"details", "m", "l", "list", "s"}) QTest::newRow(m) << QByteArray(m);
    }
    void ctrlClickCountsFilesNotCells() {
        QFETCH(QByteArray, mode);
        clickPicked(mode.constData());
        checkAll(kPicked, mode.constData());
    }

    void selectAllCountsFilesNotCells_data() { ctrlClickCountsFilesNotCells_data(); }
    void selectAllCountsFilesNotCells() {
        QFETCH(QByteArray, mode);
        openIn(mode.constData());
        QTest::keyClick(view(), Qt::Key_A, Qt::ControlModifier);
        QTest::qWait(450);
        QList<int> all;
        for(int i = 0; i < kFiles; ++i) all << i;
        checkAll(all, mode.constData());
        // and the page's own Select all (the command bar's button) gives the same
        view()->selectionModel()->clearSelection();
        QTest::qWait(450);
        w_->currentPage()->selectAll();
        QTest::qWait(450);
        checkAll(all, mode.constData());
    }

    // The app's own selection of a new item (it once asked the model for the WHOLE ROW, i.e. every column of the row, in the icon modes too: the bar said
    // "8 itens selecionados" for the one file just created, and "24" for three renamed ones: explorerrenameprompts.cpp selectRows()).
    void theNewItemAfterCreatingIsOneItem_data() { ctrlClickCountsFilesNotCells_data(); }
    void theNewItemAfterCreatingIsOneItem() {
        QFETCH(QByteArray, mode);
        openIn(mode.constData());
        QFile f(fx_.filePath(u"novo.dat"_s));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(1234, 'n')); f.close();
        ExplorerRename::editWhenListed(w_->currentPage()->folderView(), Fm::FilePath::fromLocalPath(f.fileName().toUtf8().constData()));
        QTRY_COMPARE_WITH_TIMEOUT(shownSelection(*w_), explorerStatusSelectionText(1, 1234, true), 5000);
        QCOMPARE_EQ(int(w_->currentPage()->selectedFiles().size()), 1);
        QCOMPARE_EQ(int(w_->currentPage()->selectedFilePaths().size()), 1);
        if(QWidget* editor = QApplication::focusWidget(); editor && editor != view()) QTest::keyClick(editor, Qt::Key_Escape);
        QFile::remove(f.fileName());
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config(u"/dev/shm/scc-XXXXXX"_s);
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
    app.settings().load(u"selectioncount-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    SelectionCountTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_selectioncount.moc"
