// SPDX-License-Identifier: GPL-2.0-or-later
#include "application.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filesearchdialog.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QScopeGuard>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QPalette>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>

#include "explorerfolderoptions.h"

using namespace PCManFM;

class FolderOptionsTest : public QObject {
    Q_OBJECT
    static Application* app() { return static_cast<Application*>(qApp); }
    static Fm::FilePath path(const QString& name) { return Fm::FilePath::fromLocalPath(name.toUtf8().constData()); }
    static QDialog* open(MainWindow& window) {
        showExplorerFolderOptions(&window);
        return window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
    }
    static QAbstractButton* button(QDialog* dialog, QDialogButtonBox::StandardButton role) {
        return dialog->findChild<QDialogButtonBox*>()->button(role);
    }
    static QModelIndex childIndex(TabPage* page, const QString& name) {
        const auto* model = page->folderView()->model();
        for(int i = 0; i < model->rowCount(); ++i) {
            const auto index = model->index(i, 0);
            if(index.data().toString() == name) return index;
        }
        return {};
    }

private Q_SLOTS:
    void init() {
        QFile::remove(app()->settings().profileDir(QStringLiteral("folder-options-test")) + QStringLiteral("/settings.conf"));
        app()->settings().load(QStringLiteral("folder-options-test"));
    }

    void separateModalLightThreeTabs() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto restore = qScopeGuard([palette = QApplication::palette()] { QApplication::setPalette(palette); });
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(32, 32, 32));
        dark.setColor(QPalette::WindowText, Qt::white);
        dark.setColor(QPalette::Base, QColor(28, 28, 28));
        dark.setColor(QPalette::Text, Qt::white);
        QApplication::setPalette(dark);
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY2(dialog, "Folder Options must be distinct from the legacy Preferences window");
        QCOMPARE(dialog->parentWidget(), &window);
        QVERIFY(dialog->isModal());
        QCOMPARE(dialog->size(), QSize(380, 487));
        QVERIFY(dialog->palette().color(QPalette::Window).lightness() > 200);
        QVERIFY(dialog->palette().color(QPalette::WindowText).lightness() < 100);
        const auto frame = dialog->grab().toImage();
        const auto darkInk = [&frame](const QRect& roi) {
            int pixels = 0;
            const auto ratio = frame.devicePixelRatio();
            for(int y = qRound(roi.top() * ratio); y < qRound((roi.bottom() + 1) * ratio); ++y) {
                for(int x = qRound(roi.left() * ratio); x < qRound((roi.right() + 1) * ratio); ++x) {
                    const auto c = frame.pixelColor(x, y);
                    if(c.red() < 100 && c.green() < 100 && c.blue() < 100) ++pixels;
                }
            }
            return pixels;
        };
        QVERIFY2(darkInk(QRect(9, 6, 104, 18)) > 30, "the light dialog must paint a legible title over a dark shell");
        QVERIFY2(darkInk(QRect(80, 122, 220, 18)) > 25, "the browse radio must paint dark text on the light panel");
        auto* tabs = dialog->findChild<QTabWidget*>();
        QVERIFY(tabs);
        QCOMPARE(tabs->count(), 3);
        QCOMPARE(tabs->tabText(0), QStringLiteral("Geral"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("Modo de Exibição"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("Pesquisar"));
        // Inherited shell QSS used to force 176px and transparent text on every tab.
        QVERIFY(tabs->tabBar()->tabRect(0).width() < 75);
        QVERIFY(tabs->tabBar()->tabRect(2).right() < 250);
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        showExplorerFolderOptions(&window);
        QCOMPARE(window.findChildren<QDialog*>(QStringLiteral("explorerFolderOptions")).size(), 1);
        const auto out = qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS");
        if(!out.isEmpty()) {
            for(int i = 0; i < 3; ++i) {
                tabs->setCurrentIndex(i);
                QCoreApplication::processEvents();
                QVERIFY(dialog->grab().save(QDir(out).filePath(QStringLiteral("options-%1.png").arg(i))));
            }
        }
        tabs->setCurrentIndex(0);
        tabs->tabBar()->setFocus();
        QTest::keyClick(tabs->tabBar(), Qt::Key_Right);
        QCOMPARE(tabs->currentIndex(), 1);
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")) == nullptr);
    }

    void changesAffectRealFolderClicksAndPersist() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto sub = QStringLiteral("child-folder");
        QVERIFY(QDir(root.path()).mkdir(sub));
        const auto childPath = path(root.filePath(sub));
        MainWindow window(path(root.path()));
        window.show();
        QTRY_VERIFY(childIndex(window.currentPage(), sub).isValid());
        auto* viewportView = window.currentPage()->folderView()->childView();
        const auto item = viewportView->visualRect(childIndex(window.currentPage(), sub)).center();
        QVERIFY(viewportView->viewport()->rect().contains(item));
        QTest::mouseClick(viewportView->viewport(), Qt::LeftButton, {}, item);
        QCOMPARE(window.currentPage()->path(), path(root.path()));

        auto* dialog = open(window);
        QVERIFY(dialog);
        auto* single = dialog->findChild<QRadioButton*>(QStringLiteral("openSingleClick"));
        auto* newWindow = dialog->findChild<QRadioButton*>(QStringLiteral("openOwnWindow"));
        QVERIFY(single && newWindow);
        QTest::mouseClick(single, Qt::LeftButton, {}, QPoint(6, single->height() / 2));
        QTest::mouseClick(newWindow, Qt::LeftButton, {}, QPoint(6, newWindow->height() / 2));
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
        QVERIFY(dialog->isVisible());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        auto* reset = dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults"));
        QVERIFY(reset);
        QTest::mouseClick(reset, Qt::LeftButton);
        QVERIFY(!single->isChecked() && !newWindow->isChecked());
        QTest::mouseClick(button(dialog, QDialogButtonBox::Cancel), Qt::LeftButton);
        QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")) == nullptr);

        app()->settings().load(QStringLiteral("folder-options-test"));
        PreferencesDialog legacy(QStringLiteral("behavior"));
        auto* legacySingle = legacy.findChild<QCheckBox*>(QStringLiteral("singleClick"));
        QVERIFY(legacySingle && legacySingle->isChecked());

        // Middle click still opens an explicit tab even when ordinary activation prefers windows.
        QTest::mouseClick(viewportView->viewport(), Qt::MiddleButton, {}, item);
        QTRY_COMPARE(window.currentPage()->path(), childPath);
        window.addTab(path(root.path()));
        QTRY_VERIFY(childIndex(window.currentPage(), sub).isValid());
        viewportView = window.currentPage()->folderView()->childView();
        const auto secondItem = viewportView->visualRect(childIndex(window.currentPage(), sub)).center();
        QTest::mouseClick(viewportView->viewport(), Qt::LeftButton, {}, secondItem);
        MainWindow* opened = nullptr;
        QTRY_VERIFY(([&] {
            for(auto* candidate : QApplication::topLevelWidgets()) {
                auto* other = qobject_cast<MainWindow*>(candidate);
                if(other && other != &window && other->currentPage()->path() == childPath) {
                    opened = other;
                    return true;
                }
            }
            return false;
        })());
        QCOMPARE(window.currentPage()->path(), path(root.path()));
        opened->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        dialog = open(window);
        QVERIFY(dialog);
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults")), Qt::LeftButton);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QTest::mouseClick(viewportView->viewport(), Qt::LeftButton, {}, secondItem);
        QCOMPARE(window.currentPage()->path(), path(root.path()));
        QTest::mouseDClick(viewportView->viewport(), Qt::LeftButton, {}, secondItem);
        QTRY_COMPARE(window.currentPage()->path(), childPath);
    }

    void viewAndSearchApplyOnlyTheirRealSettings() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("visible")));
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral(".secret")));
        QFile nested(root.filePath(QStringLiteral("visible/recursion-probe.txt")));
        QVERIFY(nested.open(QIODevice::WriteOnly));
        nested.close();
        const auto customPath = path(root.filePath(QStringLiteral("visible")));
        FolderSettings custom;
        custom.setCustomized(true);
        custom.setSortOrder(Qt::DescendingOrder);
        custom.setViewMode(Fm::FolderView::IconMode);
        app()->settings().saveFolderSettings(customPath, custom);
        MainWindow window(path(root.path()));
        window.show();
        auto* page = window.currentPage();
        QTRY_VERIFY(childIndex(page, QStringLiteral("visible")).isValid());
        QVERIFY(!childIndex(page, QStringLiteral(".secret")).isValid());
        page->setLegacyViewMode(Fm::FolderView::CompactMode);
        app()->settings().setSortOrder(Qt::DescendingOrder); // not part of Folder Options
        MainWindow customWindow(customPath);
        customWindow.show();
        QCOMPARE(customWindow.currentPage()->viewMode(), Fm::FolderView::IconMode);

        auto* dialog = open(window);
        QVERIFY(dialog);
        auto* tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(1);
        auto* hidden = dialog->findChild<QRadioButton*>(QStringLiteral("showHiddenFolders"));
        auto* icons = dialog->findChild<QCheckBox*>(QStringLiteral("alwaysIcons"));
        auto* useView = dialog->findChild<QPushButton*>(QStringLiteral("applyFolderView"));
        QVERIFY(hidden && icons && useView);
        const auto click = [](QAbstractButton* control) {
            control->setFocus();
            QTest::keyClick(control, Qt::Key_Space);
        };
        click(hidden);
        click(icons);
        QTest::mouseClick(useView, Qt::LeftButton);
        tabs->setCurrentIndex(2);
        auto* recurse = dialog->findChild<QCheckBox*>(QStringLiteral("searchRecursive"));
        auto* indexer = dialog->findChild<QCheckBox*>(QStringLiteral("windowsSearchIndexer"));
        QVERIFY(recurse && indexer && !indexer->isEnabled() && !indexer->toolTip().isEmpty());
        click(recurse);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(childIndex(page, QStringLiteral(".secret")).isValid());
        QVERIFY(!page->folderView()->model()->showThumbnails());
        window.addTab(path(root.path()));
        QTRY_COMPARE(window.currentPage()->viewMode(), Fm::FolderView::CompactMode);
        QCOMPARE(app()->settings().sortOrder(), Qt::DescendingOrder);
        QVERIFY(!customWindow.currentPage()->showHidden());
        QCOMPARE(customWindow.currentPage()->viewMode(), Fm::FolderView::IconMode);

        auto* filter = window.findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(filter);
        QTest::keyClicks(filter, QStringLiteral("recursion-probe"));
        QTRY_COMPARE(window.currentPage()->folderView()->model()->rowCount(), 0);
        QCOMPARE(window.currentPage()->path(), path(root.path()));
        QTest::keyClick(filter, Qt::Key_Escape);
        QTRY_VERIFY(childIndex(window.currentPage(), QStringLiteral("visible")).isValid());

        window.activateWindow();
        QTRY_COMPARE(MainWindow::lastActive(), &window);
        app()->findFiles({root.path()});
        Fm::FileSearchDialog* search = nullptr;
        for(auto* widget : QApplication::topLevelWidgets()) {
            if(auto* candidate = dynamic_cast<Fm::FileSearchDialog*>(widget)) search = candidate;
        }
        QVERIFY(search && search->recursive());
        auto* pattern = search->findChild<QComboBox*>(QStringLiteral("namePatterns"));
        QVERIFY(pattern);
        pattern->setCurrentText(QStringLiteral("^recursion-probe\\.txt$"));
        search->accept();
        QTRY_VERIFY(window.currentPage()->path().hasUriScheme("search"));
        QTRY_VERIFY(childIndex(window.currentPage(), QStringLiteral("recursion-probe.txt")).isValid());

        dialog = open(window);
        QVERIFY(dialog);
        tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(1);
        auto* reset = dialog->findChild<QPushButton*>(QStringLiteral("restoreViewDefaults"));
        QVERIFY(reset);
        QTest::mouseClick(reset, Qt::LeftButton);
        auto* resetFolders = dialog->findChild<QPushButton*>(QStringLiteral("resetFolderView"));
        QVERIFY(resetFolders);
        QTest::mouseClick(resetFolders, Qt::LeftButton);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!childIndex(page, QStringLiteral(".secret")).isValid());
        QVERIFY(page->folderView()->model()->showThumbnails());
        QCOMPARE(app()->settings().sortOrder(), Qt::DescendingOrder);
        QVERIFY(app()->settings().searchRecursive());
        QCOMPARE(page->viewMode(), Fm::FolderView::DetailedListMode);
        QCOMPARE(customWindow.currentPage()->viewMode(), Fm::FolderView::IconMode);
        QCOMPARE(app()->settings().loadFolderSettings(customPath).sortOrder(), Qt::DescendingOrder);
    }

    void clearingHistoryIsLocalAndTransactional() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto& settings = app()->settings();
        settings.setRecentFilesNumber(4);
        settings.setMaxSearchHistory(4);
        settings.addRecentFile(root.filePath(QStringLiteral("recent.txt")));
        settings.addNamePattern(QStringLiteral("test-query"));
        settings.save();
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        auto* clear = dialog->findChild<QPushButton*>(QStringLiteral("clearAppHistory"));
        QVERIFY(clear && clear->isEnabled());
        QTest::mouseClick(clear, Qt::LeftButton);
        QVERIFY(!settings.getRecentFiles().isEmpty() && !settings.namePatterns().isEmpty());
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(!settings.getRecentFiles().isEmpty() && !settings.namePatterns().isEmpty());

        dialog = open(window);
        QVERIFY(dialog);
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("clearAppHistory")), Qt::LeftButton);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
        QVERIFY(settings.getRecentFiles().isEmpty() && settings.namePatterns().isEmpty());
        settings.load(QStringLiteral("folder-options-test"));
        QVERIFY(settings.getRecentFiles().isEmpty() && settings.namePatterns().isEmpty());
        QCOMPARE(settings.getRecentFilesNumber(), 4);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    const auto env = [&](const char* key, const QString& suffix) {
        const auto dir = isolated.filePath(suffix);
        if(!QDir().mkpath(dir)) return false;
        return qputenv(key, dir.toUtf8());
    };
    if(!env("HOME", QStringLiteral("home")) || !env("XDG_CONFIG_HOME", QStringLiteral("config")) ||
       !env("XDG_DATA_HOME", QStringLiteral("data")) || !env("XDG_CACHE_HOME", QStringLiteral("cache")) ||
       !env("XDG_STATE_HOME", QStringLiteral("state")) || !env("XDG_RUNTIME_DIR", QStringLiteral("runtime"))) return 2;
    if(!QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")),
                              QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return 2;
    const QByteArray address = QByteArray("unix:path=") + isolated.filePath(QStringLiteral("no-bus")).toUtf8();
    qputenv("DBUS_SESSION_BUS_ADDRESS", address);
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    FolderOptionsTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_explorerfolderoptions.moc"
