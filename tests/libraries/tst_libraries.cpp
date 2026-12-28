// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Preferences > Libraries (docs/fidelity/libraries.md): the six user folders of the navigation pane can point somewhere else (for this
// program only), be hidden, reordered and given an own icon. Everything is driven through the real page (mouse clicks on its controls, the
// real folder / file chooser with its test script) and checked on real windows: rows of the pane, the folder a click opens, the pixels of
// the icons, the file a drop creates. Private HOME/XDG.
//   LIBRARIES_SHOTS=<dir>  writes the page (light/dark, pt and en), the confirmation box and a window with a custom icon.
#include "application.h"
#include "explorerasyncsave.h"
#include "explorerbounded.h"
#include "explorercontextmenu.h"
#include "explorerdetailspane.h"
#include "explorerproperties.h"
#include "explorercomputerpage.h"
#include "explorerfiledialog.h"
#include "explorerhomesource.h"
#include "explorerhomepage.h"
#include "explorermessagebox.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include "textfit.h"
#include "explorerlibraries.h"
#include "explorernavmenu.h"
#include "explorerquickaccess.h"
#include "explorerstyle_nav.h"

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/sidepane.h>

#include <QAccessible>
#include <QAction>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QDropEvent>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QStyle>
#include <QTabBar>
#include <QTextEdit>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTranslator>
#include <QTreeView>
#include <QTreeWidget>
#include <QtTest>

#include <atomic>
#include <fcntl.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

void put(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(f.open(QIODevice::WriteOnly)) f.write(data);
}
QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QByteArray svgOf(const char* colour) {
    return QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\" viewBox=\"0 0 32 32\"><rect width=\"32\" height=\"32\" fill=\"") + colour + "\"/></svg>";
}
// pure red: no icon of the app has a block of it
int redPixels(const QImage& image) {
    int n = 0;
    for(int y = 0; y < image.height(); ++y)
        for(int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if(c.alpha() > 200 && c.red() > 240 && c.green() < 15 && c.blue() < 15) ++n;
        }
    return n;
}

// This PC with one mounted disk whose root is `root`
class OneDisk : public ExplorerComputerSource {
public:
    OneDisk(const QString& root, QObject* parent) : ExplorerComputerSource(parent), root_(root) {}
    QList<ExplorerDriveEntry> entries() const override {
        ExplorerDriveEntry e;
        e.id = e.name = u"Disco"_s;
        e.mounted = true;
        e.uri = QUrl::fromLocalFile(root_).toString();
        e.total = 1LL << 30;
        e.free = 1LL << 29;
        return {e};
    }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString&) override {}
private:
    QString root_;
};

}  // namespace

class LibrariesTest : public QObject {
    Q_OBJECT
    QString home_, shotDir_;
    QPointer<PreferencesDialog> dialog_;

    Application* app() { return static_cast<Application*>(qApp); }
    QString xdg(const char* name) const { return home_ + u'/' + QString::fromLatin1(name); }
    QString profileDir() { return Settings::profileDir(app()->settings().profileName()); }
    QString jsonPath() { return profileDir() + u"/libraries.json"_s; }
    QStringList storedIcons() { return QDir(profileDir() + u"/library-icons"_s).entryList(QDir::Files); }

    // ---- the window and its navigation pane ----
    MainWindow* openWindow(const QString& dir) {
        auto* w = new MainWindow(Fm::FilePath::fromLocalPath(QFile::encodeName(dir).constData()));
        w->resize(1100, 760);
        w->show();
        if(!QTest::qWaitForWindowExposed(w)) return nullptr;
        QTest::qWait(300);
        return w;
    }
    static QTreeView* nav(MainWindow* w) { return w->findChild<QTreeView*>(u"explorerNavTree"_s); }
    static QModelIndex navRow(MainWindow* w, const QString& text) {
        QAbstractItemModel* m = nav(w)->model();
        for(int r = 0; r < m->rowCount(); ++r)
            if(m->index(r, 0).data().toString() == text) return m->index(r, 0);
        return {};
    }
    // the pinned rows of the pane, in the order shown: the libraries (bookmarks and places carry no pin)
    static QStringList libraryRows(MainWindow* w) {
        QStringList out;
        QAbstractItemModel* m = nav(w)->model();
        for(int r = 0; r < m->rowCount(); ++r)
            if(m->index(r, 0).data(Qt::UserRole + 101).toBool()) out << m->index(r, 0).data().toString();
        return out;
    }
    static QRect navContent(MainWindow* w, const QModelIndex& i) {
        QRect r = nav(w)->visualRect(i);
        r.setTop(r.bottom() + 1 - 32);
        return r;
    }
    static void clickNav(MainWindow* w, const QString& text) {
        const QModelIndex i = navRow(w, text);
        QVERIFY2(i.isValid(), qPrintable(text));
        QTest::mouseClick(nav(w)->viewport(), Qt::LeftButton, {}, navContent(w, i).center());
    }
    static QString pathOf(MainWindow* w) {
        const auto p = w->currentPage()->path();
        return p ? QString::fromUtf8(p.toString().get()) : QString();
    }
    static QString tabText(MainWindow* w) { return w->currentPage()->title(); }
    static QImage navIcon(MainWindow* w, const QString& text) {
        const QModelIndex i = navRow(w, text);
        if(!i.isValid()) return {};
        const QRect r = navContent(w, i);
        return nav(w)->viewport()->grab(QRect(36, r.top() + 4, 24, 24)).toImage();
    }
    static QTabBar* tabBar(MainWindow* w) {
        for(QTabBar* b : w->findChildren<QTabBar*>()) if(b->inherits("PCManFM::TabBar")) return b;
        return nullptr;
    }
    static QToolButton* leadCrumb(MainWindow* w) {
        for(QToolButton* b : w->findChildren<QToolButton*>()) if(b->property("explorerLead").toBool() && b->isVisible()) return b;
        return nullptr;
    }

    // ---- the Preferences page ----
    QTreeWidget* list() { return dialog_ ? dialog_->findChild<QTreeWidget*>(u"librariesList"_s) : nullptr; }
    QPushButton* button(const char* name) { return dialog_ ? dialog_->findChild<QPushButton*>(QString::fromLatin1(name)) : nullptr; }
    // the location field: the whole path (a long one is shown cut in the middle, with the whole one in the tool tip)
    QString shownPath() {
        auto* field = dialog_->findChild<QLineEdit*>(u"libraryPath"_s);
        if(!field || field->toolTip() != field->property("textFitFullText").toString()) return QString();
        return field->property("textFitFullText").toString();
    }
    void openPrefs() {
        dialog_ = new PreferencesDialog(u"libraries"_s);
        dialog_->show();
        QVERIFY(QTest::qWaitForWindowExposed(dialog_));
        QTest::qWait(80);
        QVERIFY2(list(), "Preferences has no Libraries page (no librariesList): the folders cannot be changed, hidden, reordered or given an icon");
        QVERIFY(list()->isVisible());
    }
    QTreeWidgetItem* item(const char* key) {
        for(int r = 0; list() && r < list()->topLevelItemCount(); ++r)
            if(list()->topLevelItem(r)->data(0, Qt::UserRole).toString() == QLatin1String(key)) return list()->topLevelItem(r);
        return nullptr;
    }
    QStringList listKeys() {
        QStringList out;
        for(int r = 0; list() && r < list()->topLevelItemCount(); ++r) out << list()->topLevelItem(r)->data(0, Qt::UserRole).toString();
        return out;
    }
    void select(const char* key) {
        QVERIFY2(item(key), key);
        const QRect r = list()->visualItemRect(item(key));
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, {}, QPoint(r.center().x(), r.center().y()));
        QCOMPARE(list()->currentItem(), item(key));
    }
    QRect checkBoxOf(const char* key) {
        const QModelIndex index = list()->model()->index(list()->indexOfTopLevelItem(item(key)), 0);
        QStyleOptionViewItem o;
        o.initFrom(list());
        o.rect = list()->visualRect(index);
        o.features = QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasDecoration;
        o.decorationSize = list()->iconSize();
        return list()->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &o, list());
    }
    // how far the pixels of a check box get from the background of its row (0..255): a box nobody can see is near 0
    int checkBoxContrast(const char* key) {
        const QImage image = list()->viewport()->grab().toImage();
        const qreal dpr = image.devicePixelRatio();
        const QRect box = checkBoxOf(key);
        const int around = qGray(image.pixel(qRound(1 * dpr), qRound(box.center().y() * dpr)));
        int far = 0;
        for(int y = box.top(); y <= box.bottom(); ++y)
            for(int x = box.left(); x <= box.right(); ++x) far = qMax(far, qAbs(qGray(image.pixel(qRound(x * dpr), qRound(y * dpr))) - around));
        return far;
    }
    void toggle(const char* key) {   // a real click on the check box of the row
        QVERIFY2(item(key), key);
        const QRect box = checkBoxOf(key);
        const Qt::CheckState before = item(key)->checkState(0);
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, {}, box.center());
        QVERIFY2(item(key)->checkState(0) != before, "the check box did not toggle");
    }
    void click(const char* name) {
        QVERIFY2(button(name), name);
        QVERIFY2(button(name)->isEnabled(), name);
        QTest::mouseClick(button(name), Qt::LeftButton);
    }
    void press(QDialogButtonBox::StandardButton which) {
        auto* box = dialog_->findChild<QDialogButtonBox*>();
        QVERIFY(box && box->button(which));
        QTest::mouseClick(box->button(which), Qt::LeftButton);
        QTest::qWait(250);
    }
    void chooseFolder(const QString& dir) {
        int asked = 0;
        ExplorerFileDialog::setScriptForTesting([&](ExplorerFileDialog& d) {
            ++asked;
            d.setDirectory(dir);
            d.accept();
        });
        click("libraryBrowse");
        ExplorerFileDialog::setScriptForTesting({});
        QCOMPARE(asked, 1);
    }
    QList<ExplorerMessageBox*> boxes() {
        QList<ExplorerMessageBox*> out;
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* b = qobject_cast<ExplorerMessageBox*>(w); b && b->isVisible()) out << b;
        return out;
    }
    // presses the button of the open box whose text contains `text`
    void answer(const QString& text) {
        QTest::qWait(150);
        QCOMPARE(boxes().size(), 1);
        for(QAbstractButton* b : boxes().first()->panel()->buttons()) {
            QString t = b->text(); t.remove(u'&');
            if(t.contains(text)) { QTest::mouseClick(b, Qt::LeftButton); QTest::qWait(100); return; }
        }
        QFAIL(qPrintable(u"no button "_s + text));
    }
    // picks the file as the icon of the selected row; returns the text of the refusal box ("" = accepted)
    QString chooseIcon(const QString& file) {
        ExplorerFileDialog::setScriptForTesting([&](ExplorerFileDialog& d) {
            d.setDirectory(QFileInfo(file).absolutePath());
            d.selectFile(QFileInfo(file).fileName());
            d.accept();
        });
        click("libraryIcon");
        ExplorerFileDialog::setScriptForTesting({});
        QTest::qWait(150);
        if(boxes().isEmpty()) return QString();
        const QString text = boxes().first()->spec().text;
        boxes().first()->close();
        QTest::qWait(100);
        return text.isEmpty() ? u"?"_s : text;
    }
    void shot(QWidget* w, const QString& name) {
        if(shotDir_.isEmpty() || !w) return;
        w->grab().save(shotDir_ + u'/' + name + u".png"_s);
    }
    void resetAll() {
        ExplorerFileDialog::setScriptForTesting({});
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QDialog*>(w) || qobject_cast<QMenu*>(w)) { w->hide(); w->deleteLater(); }
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<MainWindow*>(w)) { w->close(); w->deleteLater(); }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto hidden = app()->settings().getHiddenPlaces();
        for(const QString& h : hidden) app()->settings().setHiddenPlace(h, false);
        ExplorerLibraries::instance()->apply(ExplorerLibraries::State(), hidden.values());
        QTest::qWait(50);
    }

    const QStringList kDefaultRows{u"Downloads"_s, u"Documentos"_s, u"Imagens"_s, u"Vídeos"_s, u"Área de Trabalho"_s};

    // ---- the names of the libraries ----
    QLineEdit* nameField() { return dialog_ ? dialog_->findChild<QLineEdit*>(u"libraryName"_s) : nullptr; }
    QString nameWarning() {
        auto* l = dialog_ ? dialog_->findChild<QLabel*>(u"libraryNameWarning"_s) : nullptr;
        return l && l->isVisible() ? l->text() : QString();
    }
    // selects the row and types the name over what the field has, with real keys
    void typeName(const char* key, const QString& text) {
        select(key);
        QVERIFY2(nameField(), "the group of the selected library has no Name field (libraryName): a library cannot be renamed");
        QTest::mouseClick(nameField(), Qt::LeftButton);
        nameField()->selectAll();
        if(text.isEmpty()) QTest::keyClick(nameField(), Qt::Key_Delete);
        else QTest::keyClicks(nameField(), text);
    }
    void rename(const char* key, const QString& text, QDialogButtonBox::StandardButton then = QDialogButtonBox::Apply) {
        openPrefs();
        typeName(key, text);
        press(then);
        if(then != QDialogButtonBox::Ok && dialog_) dialog_->close();
        QTest::qWait(50);
    }
    QStringList storedNames() {
        QStringList out;
        const QJsonObject libraries = QJsonDocument::fromJson(read(jsonPath())).object().value(u"libraries"_s).toObject();
        for(auto it = libraries.begin(); it != libraries.end(); ++it)
            if(it.value().toObject().contains(u"name"_s)) out << it.key() + u'=' + it.value().toObject().value(u"name"_s).toString();
        return out;
    }
    static void go(MainWindow* w, const QString& dir) {
        w->chdir(Fm::FilePath::fromLocalPath(QFile::encodeName(dir).constData()));
        QTRY_COMPARE(pathOf(w), dir);
    }
    static QString searchHint(MainWindow* w) {
        for(QLineEdit* e : w->findChildren<QLineEdit*>())
            if(e->placeholderText().startsWith(QCoreApplication::translate("PCManFM::MainWindow", "Pesquisar em %1").section(u'%', 0, 0))) return e->placeholderText();
        return {};
    }
    // the rows of the list under the leading chevron of the address bar, read as a screen reader reads them
    QStringList placesList(MainWindow* w) {
        QStringList out;
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(250);
        QToolButton* seg = leadCrumb(w);
        if(!seg) return out;
        QTest::mouseClick(seg, Qt::LeftButton, {}, QPoint(51, seg->height() / 2));
        QTest::qWait(250);
        for(QWidget* top : QApplication::topLevelWidgets()) {
            if(top->objectName() != u"explorerCrumbFlyout"_s || !top->isVisible()) continue;
            QAccessibleInterface* a = QAccessible::queryAccessibleInterface(top);
            for(int i = 0; a && i < a->childCount(); ++i) out << a->child(i)->text(QAccessible::Name);
            top->close();
        }
        QTest::qWait(100);
        return out;
    }
    QStringList sendToRows(MainWindow* w, const QString& file) {
        QStringList out;
        GFileInfo* gi = g_file_query_info(Fm::FilePath::fromLocalPath(QFile::encodeName(file).constData()).gfile().get(), "standard::*,unix::*,time::*,access::*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
        if(!gi) return out;
        Fm::FileInfoList files;
        files.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, Fm::FilePath::fromLocalPath(QFile::encodeName(file).constData())));
        QMenu parent(w);
        QMenu* sub = ExplorerContextMenu::buildSendToMenu(&parent, files);
        if(sub) for(QAction* a : sub->actions()) out << a->text();
        return out;
    }
    static QString upTip(MainWindow* w) {
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(250);
        auto* up = w->findChild<QToolButton*>(u"explorerUp"_s);
        return up ? up->accessibleName() : QString();
    }
    static QStringList homeTileNames(MainWindow* w) {
        QStringList out;
        auto* page = w->currentPage()->homePage();
        for(int i = 0; page && i < page->tileCount(); ++i) out << page->tileName(i);
        return out;
    }

    // ---- "Renomear" where an item is shown as a library ----
    static QLineEdit* renameEditor(QWidget* top) {
        for(QLineEdit* e : top->findChildren<QLineEdit*>(u"libraryRenameEditor"_s)) if(e->isVisible()) return e;
        return nullptr;
    }
    static QString renameWarning(QWidget* top) {
        for(QLabel* l : top->findChildren<QLabel*>(u"libraryRenameWarning"_s)) if(l->isVisible()) return l->text();
        return {};
    }
    // the folders of the personal folder as the disk has them
    QStringList foldersOnDisk() const { return QDir(home_).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name); }
    // libfm's own "rename the file" box, which renames on disk: it must never come up from a library (closed if it does)
    struct NoFileBox {
        QTimer timer;
        int seen = 0;
        NoFileBox() {
            QObject::connect(&timer, &QTimer::timeout, &timer, [this] {
                if(auto* box = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) { ++seen; box->reject(); }
            });
            timer.start(20);
        }
    };
    static QTreeView* paneOf(QWidget* w) { return w->findChild<QTreeView*>(u"explorerNavTree"_s); }
    static QModelIndex paneRow(QWidget* w, const QString& text) {
        QAbstractItemModel* m = paneOf(w)->model();
        for(int r = 0; r < m->rowCount(); ++r)
            if(m->index(r, 0).data().toString() == text) return m->index(r, 0);
        return {};
    }
    static QRect paneContent(QWidget* w, const QModelIndex& i) {
        QRect r = paneOf(w)->visualRect(i);
        r.setTop(r.bottom() + 1 - 32);
        return r;
    }
    static QMenu* contextMenuAt(QWidget* viewport, const QPoint& pos) {
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, viewport->mapToGlobal(pos));
        QApplication::sendEvent(viewport, &ev);
        QTest::qWait(150);
        return qobject_cast<QMenu*>(QApplication::activePopupWidget());
    }
    static QMenu* paneMenu(QWidget* w, const QString& row) {
        const QModelIndex i = paneRow(w, row);
        return i.isValid() ? contextMenuAt(paneOf(w)->viewport(), paneContent(w, i).center()) : nullptr;
    }
    // the "Renomear" of a menu: a row of the classic list or the button of the icon row of the Windows 11 one; null = the menu has none
    static QAction* renameRow(QMenu* menu) {
        for(QAction* a : menu->actions()) {
            const bool pane = a->property("explorerNavCmd").isValid() && a->property("explorerNavCmd").toInt() == int(ExplorerNavMenu::Cmd::Rename);
            if(a->isVisible() && a->isEnabled() && (pane || a->objectName() == u"explorerHomeRename"_s)) return a;
        }
        return nullptr;
    }
    static QWidget* renameButton(QMenu* menu) {
        QWidget* b = menu->findChild<QWidget*>(u"menuRename"_s);
        return b && b->isVisible() && b->isEnabled() ? b : nullptr;
    }
    static bool offersRename(QMenu* menu) { return menu && (renameRow(menu) || renameButton(menu)); }
    static bool clickRename(QMenu* menu) {
        if(!offersRename(menu)) { if(menu) menu->close(); return false; }
        if(QAction* a = renameRow(menu)) QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(a).center());
        else QTest::mouseClick(renameButton(menu), Qt::LeftButton);
        QTest::qWait(120);
        return true;
    }
    static void key(Qt::Key k) {
        QVERIFY(QApplication::focusWidget());
        QTest::keyClick(QApplication::focusWidget(), k);
        QTest::qWait(30);
    }
    static void type(const QString& text) {
        auto* e = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        QVERIFY2(e && e->objectName() == u"libraryRenameEditor"_s, "the rename editor does not have the keyboard");
        QTest::keyClicks(e, text);
    }
    // F2 with the keyboard on the row of the pane
    static void f2OnPane(QWidget* w, const QString& row) {
        QTRY_VERIFY2(paneRow(w, row).isValid(), qPrintable(row));   // the pane follows a new name in the next turn
        const QModelIndex i = paneRow(w, row);
        paneOf(w)->setFocus(Qt::TabFocusReason);
        paneOf(w)->setCurrentIndex(i);
        key(Qt::Key_F2);
    }
    static void selectInView(MainWindow* w, const QString& name) {
        QAbstractItemView* view = w->currentPage()->folderView()->childView();
        const auto found = [&] { return view->model()->match(view->model()->index(0, 0), Qt::DisplayRole, name, 1, Qt::MatchExactly); };
        QTRY_VERIFY(!found().isEmpty());
        view->setFocus();
        view->selectionModel()->setCurrentIndex(found().first(), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::qWait(400);
    }
    static int tileOf(MainWindow* w, const QString& name) {
        auto* page = w->currentPage()->homePage();
        for(int i = 0; page && i < page->tileCount(); ++i) if(page->tileName(i) == name) return i;
        return -1;
    }

private Q_SLOTS:
    void initTestCase() {
        shotDir_ = qEnvironmentVariable("LIBRARIES_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        home_ = QDir::homePath();
        // no Music folder: an XDG folder that does not exist has no row (and keeps having none while nothing is changed)
        for(const char* n : {"Downloads", "Documents", "Pictures", "Videos", "Desktop"}) QDir().mkpath(xdg(n));
        for(const char* n : {"fx/Baixados", "fx/Outra", "fx/Musicas2"}) QDir().mkpath(xdg(n));
        put(xdg("fx/Baixados/dentro.txt"), "x");
        put(xdg("Downloads/original.txt"), "kept");
    }
    void cleanup() { resetAll(); }

    void untouchedProfileKeepsTheSidebarAndWritesNothing() {
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        QCOMPARE(libraryRows(w), kDefaultRows);
        openPrefs();
        QCOMPARE(listKeys(), (QStringList{u"downloads"_s, u"documents"_s, u"pictures"_s, u"music"_s, u"videos"_s, u"desktop"_s}));
        for(int r = 0; r < 6; ++r) QCOMPARE(list()->topLevelItem(r)->checkState(0), Qt::Checked);
        press(QDialogButtonBox::Ok);
        QVERIFY(!QFile::exists(jsonPath()));
        QCOMPARE(libraryRows(w), kDefaultRows);
    }

    void theNewFolderCountsOnlyAfterApplyAndEveryWindowFollows() {
        auto* w = openWindow(xdg("fx"));
        auto* other = openWindow(xdg("fx"));
        QVERIFY(w && other);
        const QByteArray userDirs = read(home_ + u"/.config/user-dirs.dirs"_s);
        // Cancel: nothing changes
        openPrefs();
        select("downloads");
        QCOMPARE(shownPath(), xdg("Downloads"));
        chooseFolder(xdg("fx/Baixados"));
        QCOMPARE(shownPath(), xdg("fx/Baixados"));
        press(QDialogButtonBox::Cancel);
        QVERIFY(!QFile::exists(jsonPath()));
        clickNav(w, u"Downloads"_s);
        QTRY_COMPARE(pathOf(w), xdg("Downloads"));
        // Apply: every window, at once
        openPrefs();
        select("downloads");
        chooseFolder(xdg("fx/Baixados"));
        press(QDialogButtonBox::Apply);
        QVERIFY(QFile::exists(jsonPath()));
        QCOMPARE(libraryRows(w), kDefaultRows);   // the names stay the library's
        for(MainWindow* win : {w, other}) {
            clickNav(win, u"Downloads"_s);
            QTRY_COMPARE(pathOf(win), xdg("fx/Baixados"));
            QTRY_COMPARE(tabText(win), u"Downloads"_s);
            QTRY_COMPARE(nav(win)->currentIndex().data().toString(), u"Downloads"_s);
        }
        // Home: the known-folder tile points to the new place
        w->chdir(Fm::FilePath::fromUri("home:///"));
        QTRY_VERIFY(w->currentPage()->isHomePage());
        const QString uri = QUrl::fromLocalFile(xdg("fx/Baixados")).toString();
        QTRY_VERIFY2(w->currentPage()->homePage()->tileUris().contains(uri), qPrintable(w->currentPage()->homePage()->tileUris().join(u' ')));
        QVERIFY(!w->currentPage()->homePage()->tileUris().contains(QUrl::fromLocalFile(xdg("Downloads")).toString()));
        // nothing of the system was touched and no file moved
        QCOMPARE(read(home_ + u"/.config/user-dirs.dirs"_s), userDirs);
        QCOMPARE(read(xdg("Downloads/original.txt")), QByteArray("kept"));
    }

    void hiddenAndReorderedRowsFollowInEveryWindow() {
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        // Cancel drops a reorder, a switched-off row and an icon
        openPrefs();
        toggle("documents");
        select("videos");
        click("libraryUp");
        put(xdg("fx/cancel.svg"), "<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'><rect width='8' height='8'/></svg>");
        QCOMPARE(chooseIcon(xdg("fx/cancel.svg")), QString());
        QTest::qWait(150);   // long enough for the pane to have followed, had anything been applied
        QCOMPARE(libraryRows(w), kDefaultRows);
        press(QDialogButtonBox::Cancel);
        QCOMPARE(libraryRows(w), kDefaultRows);
        QVERIFY(!QFile::exists(jsonPath()));
        QVERIFY(!ExplorerLibraries::hasCustomIcons());
        openPrefs();
        toggle("pictures");
        select("videos");
        click("libraryUp"); click("libraryUp"); click("libraryUp"); click("libraryUp");
        QVERIFY(!button("libraryUp")->isEnabled());
        select("downloads");
        click("libraryDown");
        QCOMPARE(listKeys(), (QStringList{u"videos"_s, u"documents"_s, u"downloads"_s, u"pictures"_s, u"music"_s, u"desktop"_s}));
        QTest::qWait(150);
        QCOMPARE(libraryRows(w), kDefaultRows);   // not yet
        QVERIFY(!QFile::exists(jsonPath()));
        press(QDialogButtonBox::Ok);
        const QStringList wanted{u"Vídeos"_s, u"Documentos"_s, u"Downloads"_s, u"Área de Trabalho"_s};
        QTRY_COMPARE(libraryRows(w), wanted);
        auto* later = openWindow(xdg("fx"));
        QCOMPARE(libraryRows(later), wanted);
        // the desktop can be hidden too, and shown again
        openPrefs();
        QCOMPARE(listKeys().constFirst(), u"videos"_s);
        QCOMPARE(item("pictures")->checkState(0), Qt::Unchecked);
        toggle("desktop");
        press(QDialogButtonBox::Apply);
        QTRY_COMPARE(libraryRows(w), (QStringList{u"Vídeos"_s, u"Documentos"_s, u"Downloads"_s}));
        QVERIFY(!navRow(w, u"Área de Trabalho"_s).isValid());
        toggle("desktop");
        toggle("pictures");
        press(QDialogButtonBox::Apply);
        QTRY_COMPARE(libraryRows(w), (QStringList{u"Vídeos"_s, u"Documentos"_s, u"Downloads"_s, u"Imagens"_s, u"Área de Trabalho"_s}));
    }

    void draggingARowReordersTheList() {
        openPrefs();
        const QModelIndex from = list()->model()->index(list()->indexOfTopLevelItem(item("desktop")), 0);
        // what the list's own drag carries (the real gesture needs a window system: checked in a private Xephyr, docs/fidelity/libraries.md)
        QMimeData* mime = list()->model()->mimeData({from, from.siblingAtColumn(1)});
        mime->setData(u"application/x-explorerqt-library-row"_s, "desktop");
        list()->setCurrentIndex(from);
        const QRect first = list()->visualItemRect(item("downloads"));
        const QPointF above(first.center().x(), first.top() + 2);
        QDragEnterEvent enter(above.toPoint(), Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(list()->viewport(), &enter);
        QDropEvent drop(above, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(list()->viewport(), &drop);
        delete mime;
        QTest::qWait(100);
        // a drag that comes from elsewhere moves nothing
        QMimeData foreign;
        foreign.setUrls({QUrl::fromLocalFile(home_)});
        QDragEnterEvent other(above.toPoint(), Qt::CopyAction, &foreign, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(list()->viewport(), &other);
        QVERIFY(!other.isAccepted());
        QCOMPARE(listKeys(), (QStringList{u"desktop"_s, u"downloads"_s, u"documents"_s, u"pictures"_s, u"music"_s, u"videos"_s}));
        for(int r = 0; r < 6; ++r) QCOMPARE(list()->topLevelItem(r)->checkState(0), Qt::Checked);
        auto* w = openWindow(xdg("fx"));
        press(QDialogButtonBox::Ok);
        QTRY_COMPARE(libraryRows(w).constFirst(), u"Área de Trabalho"_s);
    }

    void theCustomIconShowsInSidebarTabAddressHomeAndFileView() {
        const QString art = xdg("fx/red.svg");
        put(art, svgOf("#ff0000"));
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        QCOMPARE(redPixels(navIcon(w, u"Downloads"_s)), 0);
        openPrefs();
        select("downloads");
        chooseFolder(xdg("fx/Baixados"));
        QCOMPARE(chooseIcon(art), QString());
        QVERIFY2(!QFile::exists(profileDir() + u"/library-icons"_s), "nothing may be written before OK / Apply");
        QVERIFY(QFile::remove(art));   // the chosen file is not needed any more
        press(QDialogButtonBox::Apply);
        QCOMPARE(storedIcons().size(), 1);
        QVERIFY(redPixels(navIcon(w, u"Downloads"_s)) > 100);
        QCOMPARE(redPixels(navIcon(w, u"Documentos"_s)), 0);
        // the folder itself in a file view
        QAbstractItemModel* files = w->currentPage()->folderView()->childView()->model();
        const auto iconOf = [&](const QString& name) {
            for(int r = 0; r < files->rowCount(); ++r)
                if(files->index(r, 0).data().toString() == name) return files->index(r, 0).data(Qt::DecorationRole).value<QIcon>().pixmap(48, 48).toImage();
            return QImage();
        };
        QTRY_VERIFY(!iconOf(u"Baixados"_s).isNull());
        QVERIFY(redPixels(iconOf(u"Baixados"_s)) > 1000);
        QCOMPARE(redPixels(iconOf(u"Outra"_s)), 0);
        // tab and address bar while the folder is open, and back to the usual ones elsewhere
        QVERIFY(tabBar(w) && leadCrumb(w));
        QCOMPARE(redPixels(leadCrumb(w)->grab().toImage()), 0);
        clickNav(w, u"Downloads"_s);
        QTRY_COMPARE(pathOf(w), xdg("fx/Baixados"));
        QTRY_VERIFY(redPixels(tabBar(w)->tabIcon(tabBar(w)->currentIndex()).pixmap(16, 16).toImage()) > 100);
        QTRY_VERIFY(leadCrumb(w) && redPixels(leadCrumb(w)->grab().toImage()) > 100);
        shot(w, u"window-custom-icon"_s);
        clickNav(w, u"Documentos"_s);
        QTRY_COMPARE(pathOf(w), xdg("Documents"));
        QTRY_COMPARE(redPixels(tabBar(w)->tabIcon(tabBar(w)->currentIndex()).pixmap(16, 16).toImage()), 0);
        QTRY_VERIFY(leadCrumb(w) && redPixels(leadCrumb(w)->grab().toImage()) == 0);
        // Home
        w->chdir(Fm::FilePath::fromUri("home:///"));
        QTRY_VERIFY(w->currentPage()->isHomePage());
        QTRY_VERIFY(redPixels(w->currentPage()->homePage()->grab().toImage()) > 400);
        shot(w, u"home-custom-icon"_s);
        // back to the standard icon, live
        openPrefs();
        select("downloads");
        click("libraryIconDefault");
        press(QDialogButtonBox::Apply);
        QTRY_COMPARE(redPixels(navIcon(w, u"Downloads"_s)), 0);
        QTRY_COMPARE(redPixels(w->currentPage()->homePage()->grab().toImage()), 0);
        QCOMPARE(storedIcons(), QStringList());
    }

    void pngAndIcoAreAcceptedAndBadFilesRefused() {
        QImage red(64, 64, QImage::Format_ARGB32);
        red.fill(QColor(255, 0, 0));
        QVERIFY(red.save(xdg("fx/red.png")));
        QVERIFY(red.save(xdg("fx/red.ico"), "ICO"));
        put(xdg("fx/text.png"), "this is not a picture");
        put(xdg("fx/broken.svg"), "<svg");
        put(xdg("fx/huge.svg"), svgOf("#ff0000") + QByteArray(1100 * 1024, ' '));
        QImage wide(5000, 8, QImage::Format_ARGB32);
        wide.fill(Qt::red);
        QVERIFY(wide.save(xdg("fx/wide.png")));
        auto* w = openWindow(xdg("fx"));
        openPrefs();
        select("documents");
        for(const char* bad : {"fx/text.png", "fx/broken.svg", "fx/huge.svg", "fx/wide.png"}) {
            QVERIFY2(!chooseIcon(xdg(bad)).isEmpty(), bad);
            QVERIFY2(!button("libraryIconDefault")->isEnabled(), bad);
        }
        for(const char* good : {"fx/red.png", "fx/red.ico"}) {
            QCOMPARE(chooseIcon(xdg(good)), QString());
            press(QDialogButtonBox::Apply);
            QVERIFY2(redPixels(navIcon(w, u"Documentos"_s)) > 100, good);
            QCOMPARE(storedIcons().size(), 1);   // the one in use, never the old ones
        }
    }

    void restoreDefaultAsksAndRestoresEverything() {
        put(xdg("fx/red.svg"), svgOf("#ff0000"));
        auto* w = openWindow(xdg("fx"));
        openPrefs();
        select("downloads");
        chooseFolder(xdg("fx/Baixados"));
        QCOMPARE(chooseIcon(xdg("fx/red.svg")), QString());
        toggle("documents");
        select("videos");
        click("libraryUp");
        press(QDialogButtonBox::Apply);
        const QStringList changed{u"Downloads"_s, u"Imagens"_s, u"Vídeos"_s, u"Área de Trabalho"_s};
        QTRY_COMPARE(libraryRows(w), (QStringList{u"Downloads"_s, u"Imagens"_s, u"Vídeos"_s, u"Área de Trabalho"_s}));
        // answering "no" keeps the page as it was
        click("libraryRestoreAll");
        QTest::qWait(150);
        QVERIFY(!boxes().isEmpty());
        shot(boxes().first(), u"confirm-pt-light"_s);
        answer(u"Cancelar"_s);
        QCOMPARE(item("documents")->checkState(0), Qt::Unchecked);
        QVERIFY(button("libraryIconDefault") != nullptr);
        // "yes", then Cancel: still nothing
        click("libraryRestoreAll");
        answer(u"Restaurar"_s);
        QCOMPARE(item("documents")->checkState(0), Qt::Checked);
        press(QDialogButtonBox::Cancel);
        QCOMPARE(libraryRows(w), changed);
        // "yes" and OK: location, visibility, order and icons
        openPrefs();
        click("libraryRestoreAll");
        answer(u"Restaurar"_s);
        press(QDialogButtonBox::Ok);
        QTRY_COMPARE(libraryRows(w), kDefaultRows);
        QCOMPARE(redPixels(navIcon(w, u"Downloads"_s)), 0);
        clickNav(w, u"Downloads"_s);
        QTRY_COMPARE(pathOf(w), xdg("Downloads"));
        QVERIFY(!QFile::exists(jsonPath()));
        QCOMPARE(storedIcons(), QStringList());
    }

    void restoreOfOneRowLeavesTheOthersAlone() {
        openPrefs();
        select("downloads");
        chooseFolder(xdg("fx/Baixados"));
        select("documents");
        chooseFolder(xdg("fx/Outra"));
        toggle("documents");
        press(QDialogButtonBox::Apply);
        select("documents");
        click("libraryRestoreItem");
        QCOMPARE(item("documents")->checkState(0), Qt::Checked);
        QCOMPARE(shownPath(), xdg("Documents"));
        select("downloads");
        QCOMPARE(shownPath(), xdg("fx/Baixados"));
    }

    void aMissingFolderKeepsItsRowAndSameFolderOrHomeWork() {
        auto* w = openWindow(xdg("fx"));
        QDir().mkpath(xdg("fx/Sumida"));
        openPrefs();
        select("music");
        chooseFolder(xdg("fx/Sumida"));
        select("pictures");
        chooseFolder(xdg("fx/Outra"));
        select("videos");
        chooseFolder(xdg("fx/Outra"));   // two libraries, one folder
        select("documents");
        chooseFolder(home_);             // the personal folder itself
        QVERIFY(QDir(xdg("fx/Sumida")).removeRecursively());
        press(QDialogButtonBox::Ok);
        QTRY_COMPARE(libraryRows(w), (QStringList{u"Downloads"_s, u"Documentos"_s, u"Imagens"_s, u"Músicas"_s, u"Vídeos"_s, u"Área de Trabalho"_s}));
        for(const char* name : {"Imagens", "Vídeos"}) {
            clickNav(w, QString::fromUtf8(name));
            QTRY_COMPARE(pathOf(w), xdg("fx/Outra"));
        }
        clickNav(w, u"Documentos"_s);
        QTRY_COMPARE(pathOf(w), home_);
        w->chdir(Fm::FilePath::fromUri("home:///"));
        QTRY_VERIFY(w->currentPage()->isHomePage());
        QTRY_VERIFY(w->currentPage()->homePage()->tileUris().contains(QUrl::fromLocalFile(xdg("fx/Sumida")).toString()));
        QVERIFY(w->currentPage()->homePage()->tileUris().contains(QUrl::fromLocalFile(home_).toString()));
        // the folder that vanished: the row is there, opening it answers with the usual error of a missing folder, the window stays usable
        QStringList errors;
        QTimer closer;
        connect(&closer, &QTimer::timeout, this, [&] {
            for(QWidget* t : QApplication::topLevelWidgets()) if(auto* d = qobject_cast<QDialog*>(t); d && d->isVisible()) { errors << d->windowTitle(); d->reject(); }
        });
        closer.start(50);
        clickNav(w, u"Músicas"_s);
        QTest::qWait(1500);
        closer.stop();
        QVERIFY(!errors.isEmpty() || pathOf(w) == xdg("fx/Sumida"));
        QVERIFY(navRow(w, u"Músicas"_s).isValid());
        clickNav(w, u"Downloads"_s);
        QTRY_COMPARE(pathOf(w), xdg("Downloads"));
    }

    void aFileDroppedOnTheRowGoesToTheChosenFolder() {
        auto* w = openWindow(xdg("fx"));
        openPrefs();
        select("downloads");
        chooseFolder(xdg("fx/Baixados"));
        press(QDialogButtonBox::Ok);
        put(xdg("fx/Outra/solto.txt"), "drop me");
        const QModelIndex i = navRow(w, u"Downloads"_s);
        QVERIFY(i.isValid());
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(xdg("fx/Outra/solto.txt"))});
        const QPoint pos = navContent(w, i).center();
        const Qt::DropActions possible = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
        QDragEnterEvent enter(pos, possible, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(nav(w)->viewport(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(pos, possible, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(nav(w)->viewport(), &drop);
        QTRY_COMPARE_WITH_TIMEOUT(read(xdg("fx/Baixados/solto.txt")), QByteArray("drop me"), 8000);
        QVERIFY(!QFile::exists(xdg("Downloads/solto.txt")));
    }

    void unpinAndPinFromTheSidebarAgreeWithThePage_data() {
        QTest::addColumn<bool>("relocated");
        QTest::newRow("standard folder") << false;
        QTest::newRow("relocated folder") << true;
    }
    void unpinAndPinFromTheSidebarAgreeWithThePage() {
        QFETCH(bool, relocated);
        auto* w = openWindow(xdg("fx"));
        if(relocated) {
            openPrefs();
            select("videos");
            chooseFolder(xdg("fx/Musicas2"));
            press(QDialogButtonBox::Ok);
        }
        const QModelIndex i = navRow(w, u"Vídeos"_s);
        QVERIFY(i.isValid());
        const QPoint pos = navContent(w, i).center();
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, nav(w)->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(nav(w)->viewport(), &ev);
        QTest::qWait(100);
        QAction* unpin = nullptr;
        for(QWidget* t : QApplication::topLevelWidgets())
            if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible()) {
                for(QAction* a : m->actions()) { QString s = a->text(); s.remove(u'&'); if(s.startsWith(u"Desafixar do Acesso rápido"_s)) unpin = a; }
                QVERIFY(unpin);
                unpin->trigger();
                m->close();
            }
        QVERIFY(unpin);
        QTRY_VERIFY(!navRow(w, u"Vídeos"_s).isValid());
        openPrefs();
        QCOMPARE(item("videos")->checkState(0), Qt::Unchecked);
        toggle("videos");
        press(QDialogButtonBox::Ok);
        QTRY_VERIFY(navRow(w, u"Vídeos"_s).isValid());
        clickNav(w, u"Vídeos"_s);
        QTRY_COMPARE(pathOf(w), relocated ? xdg("fx/Musicas2") : xdg("Videos"));
    }

    // A library moved to the root of a disk: This PC keeps its own tab and tiles, the folder gets the library's picture, and unpinning the
    // library from the pane switches the library off without hiding the disk.
    void thisPcKeepsItsOwnFaceWhenALibraryIsTheDisk() {
        const QString disk = xdg("fx/Baixados");
        explorerSetComputerSourceFactory([disk](QObject* parent) { return new OneDisk(disk, parent); });
        const auto restore = qScopeGuard([] { explorerSetComputerSourceFactory({}); });
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        const Fm::FilePath computer = Fm::FilePath::fromUri("computer:///");
        w->chdir(computer);
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        ExplorerComputerPage* page = w->currentPage()->computerPage();
        QTRY_VERIFY(page->isVisible() && page->itemCount() == 1);
        const auto tabIcon = [&] { return tabBar(w)->tabIcon(tabBar(w)->currentIndex()).pixmap(16, 16).toImage(); };
        const auto tile = [&] { return page->viewport()->grab(page->tileRect(u"Disco"_s)).toImage(); };
        const QString title = tabText(w);
        const QImage face = tabIcon(), art = tile();

        ExplorerLibraries::State next;
        next.libraries[ExplorerLibraries::Downloads].path = disk;
        put(xdg("fx/red.svg"), svgOf("#ff0000"));
        QString error;
        QVERIFY2(ExplorerLibraries::readIcon(xdg("fx/red.svg"), next.libraries[ExplorerLibraries::Downloads], &error), qPrintable(error));
        ExplorerLibraries::instance()->apply(next);
        QTRY_VERIFY(redPixels(navIcon(w, u"Downloads"_s)) > 100);
        QCOMPARE(tabText(w), title);
        QCOMPARE(tabIcon(), face);
        QCOMPARE(tile(), art);

        page->openEntry(u"Disco"_s);
        QTRY_COMPARE(pathOf(w), disk);
        QTRY_VERIFY(redPixels(tabIcon()) > 100);
        w->chdir(computer);
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        QTRY_COMPARE(tabIcon(), face);
        QCOMPARE(tabText(w), title);

        const QModelIndex i = navRow(w, u"Downloads"_s);
        QVERIFY(i.isValid());
        const QPoint pos = navContent(w, i).center();
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, nav(w)->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(nav(w)->viewport(), &ev);
        QTest::qWait(100);
        QAction* unpin = nullptr;
        for(QWidget* t : QApplication::topLevelWidgets())
            if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible()) {
                for(QAction* a : m->actions()) { QString s = a->text(); s.remove(u'&'); if(s.startsWith(u"Desafixar do Acesso rápido"_s)) unpin = a; }
                QVERIFY(unpin);
                unpin->trigger();
                m->close();
            }
        QVERIFY(unpin);
        QTRY_VERIFY(!navRow(w, u"Downloads"_s).isValid());
        QVERIFY2(app()->settings().getHiddenPlaces().isEmpty(), "unpinning the library hid the disk as a place too");
        QCOMPARE(page->itemCount(), 1);
    }

    // A library moved to the root of a disk is that disk's row in Quick access already: "Pin to Quick access" never adds a second one.
    void pinningTheDiskOfALibraryAddsNoSecondRow() {
        const QString disk = xdg("fx/Baixados");
        explorerSetComputerSourceFactory([disk](QObject* parent) { return new OneDisk(disk, parent); });
        const auto restore = qScopeGuard([] { explorerSetComputerSourceFactory({}); });
        ExplorerLibraries::State next;
        next.libraries[ExplorerLibraries::Downloads].path = disk;
        ExplorerLibraries::instance()->apply(next);
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        ExplorerComputerPage* page = w->currentPage()->computerPage();
        QTRY_VERIFY(page->itemCount() == 1);
        const auto bookmarksOfDisk = [&disk] {
            int n = 0;
            for(const auto& item : Fm::Bookmarks::globalInstance()->items())
                if(QString::fromUtf8(item->path().toString().get()) == disk) ++n;
            return n;
        };
        const auto pinRow = [page] {
            std::unique_ptr<QMenu> menu(page->buildContextMenu(u"Disco"_s, true));
            QAction* a = menu->findChild<QAction*>(u"explorerComputerPin"_s);
            const QString text = a ? a->text().remove(u'&') : QString();
            return std::make_pair(std::move(menu), text);
        };
        {
            const auto [menu, text] = pinRow();
            QCOMPARE(text, u"Desafixar do Acesso rápido"_s);   // it is in Quick access: the library's row
        }
        // the other ways of pinning a folder add nothing either
        w->chdir(Fm::FilePath::fromLocalPath(QFile::encodeName(disk).constData()));
        QTRY_COMPARE(pathOf(w), disk);
        auto* add = w->findChild<QAction*>(u"actionAddToBookmarks"_s);
        QVERIFY(add);
        add->trigger();
        std::unique_ptr<ExplorerHomeSource> home(explorerCreateHomeSource(nullptr));
        QVERIFY(home->isPinned(QUrl::fromLocalFile(disk).toString()));
        home->setPinned(QUrl::fromLocalFile(disk).toString(), true);
        QTest::qWait(100);
        QCOMPARE(bookmarksOfDisk(), 0);
        // unpinning it there switches the library off, once, without hiding the disk as a place
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        page = w->currentPage()->computerPage();
        QTRY_VERIFY(page->itemCount() == 1);
        {
            std::unique_ptr<QMenu> menu(page->buildContextMenu(u"Disco"_s, true));
            menu->findChild<QAction*>(u"explorerComputerPin"_s)->trigger();
        }
        QTRY_VERIFY(!navRow(w, u"Downloads"_s).isValid());
        QVERIFY(app()->settings().getHiddenPlaces().isEmpty());
        // and pinning again brings the library back, not a bookmark
        {
            std::unique_ptr<QMenu> menu(page->buildContextMenu(u"Disco"_s, true));
            QAction* a = menu->findChild<QAction*>(u"explorerComputerPin"_s);
            QCOMPARE(a->text().remove(u'&'), u"Fixar no Acesso rápido"_s);
            a->trigger();
        }
        QTRY_VERIFY(navRow(w, u"Downloads"_s).isValid());
        QCOMPARE(bookmarksOfDisk(), 0);
    }

    // A picture can name other files and can expand without end: such an SVG is refused before anything draws it.
    void aHostileSvgIconIsRefused_data() {
        QTest::addColumn<QByteArray>("svg");
        QTest::addColumn<bool>("accepted");
        const QByteArray head = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"32\" height=\"32\" viewBox=\"0 0 32 32\">";
        const auto svg = [&head](const QByteArray& body) { return head + body + "</svg>"; };
        const QByteArray fifo = QFile::encodeName(xdg("fx/pipe.png"));
        QByteArray laughs = "<defs><rect id=\"l0\" width=\"1\" height=\"1\"/>";
        for(int i = 1; i <= 10; ++i) {
            laughs += "<g id=\"l" + QByteArray::number(i) + "\">";
            for(int k = 0; k < 10; ++k) laughs += "<use xlink:href=\"#l" + QByteArray::number(i - 1) + "\"/>";
            laughs += "</g>";
        }
        laughs += "</defs><use href=\"#l10\"/>";
        QByteArray deep;
        for(int i = 0; i < 200; ++i) deep += "<g>";
        deep += "<rect width=\"1\" height=\"1\"/>";
        for(int i = 0; i < 200; ++i) deep += "</g>";

        QTest::newRow("image: a FIFO") << svg("<image width=\"32\" height=\"32\" xlink:href=\"" + fifo + "\"/>") << false;
        QTest::newRow("image: plain href") << svg("<image width=\"32\" height=\"32\" href=\"/etc/hostname\"/>") << false;
        QTest::newRow("image: data") << svg("<image width=\"1\" height=\"1\" href=\"data:image/png;base64,AAAA\"/>") << false;
        QTest::newRow("use: another file") << svg("<use xlink:href=\"other.svg#a\"/>") << false;
        QTest::newRow("style: external url") << svg("<rect width=\"9\" height=\"9\" style=\"fill:url(file:///etc/passwd#a)\"/>") << false;
        QTest::newRow("css: import") << svg("<style>@import \"x.css\";</style><rect width=\"9\" height=\"9\"/>") << false;
        QTest::newRow("external style sheet") << "<?xml-stylesheet href=\"" + fifo + "\" type=\"text/css\"?>" + svg("<rect width=\"9\" height=\"9\"/>") << false;
        QTest::newRow("use: expands without end") << svg(laughs) << false;
        QTest::newRow("use: a cycle") << svg("<g id=\"a\"><use href=\"#b\"/></g><g id=\"b\"><use href=\"#a\"/></g>") << false;
        QTest::newRow("entities") << "<!DOCTYPE svg [<!ENTITY a \"aaaaaaaaaa\"><!ENTITY b \"&a;&a;&a;&a;&a;&a;\">]>" + svg("<text>&b;</text>") << false;
        QTest::newRow("external entity") << "<!DOCTYPE svg [<!ENTITY a SYSTEM \"" + fifo + "\">]>" + svg("<text>&a;</text>") << false;
        QTest::newRow("too deep") << svg(deep) << false;
        QTest::newRow("compressed") << QByteArray("\x1f\x8b\x08\x00<svg", 8) << false;
        QTest::newRow("broken") << QByteArray("<svg><rect></svg>") << false;

        QTest::newRow("effects are left out") << svg("<defs><filter id=\"f\"><feGaussianBlur stdDeviation=\"100000\"/></filter>"
                                                     "<marker id=\"m\"><rect width=\"9\" height=\"9\"/></marker></defs>"
                                                     "<rect width=\"32\" height=\"32\" fill=\"#f00\" filter=\"url(#f)\"/>") << true;
        QTest::newRow("a symbol") << svg("<symbol id=\"s\"><rect width=\"32\" height=\"32\" fill=\"#f00\"/></symbol><use href=\"#s\"/>") << true;
        QTest::newRow("endless dashes") << svg("<rect width=\"32\" height=\"32\" fill=\"#f00\"/>"
                                              "<path d=\"M0 1H1e9\" stroke=\"#f00\" stroke-dasharray=\"0.001\"/>") << true;
        QTest::newRow("plain") << svg("<rect width=\"32\" height=\"32\" fill=\"#f00\"/>") << true;
        QTest::newRow("with a public doctype") << "<?xml version=\"1.0\"?><!DOCTYPE svg PUBLIC \"-//W3C//DTD SVG 1.1//EN\" \"http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd\">"
                                                      + svg("<rect width=\"32\" height=\"32\" fill=\"#f00\"/>") << true;
        QTest::newRow("gradients and a few clones") << svg("<defs><linearGradient id=\"a\"><stop offset=\"0\" stop-color=\"#f00\"/></linearGradient>"
                                                          "<linearGradient id=\"b\" xlink:href=\"#a\"/><rect id=\"r\" width=\"8\" height=\"32\" fill=\"url(#b)\"/></defs>"
                                                          "<style>.k{stroke:none}</style><use href=\"#r\"/><use xlink:href=\"#r\" x=\"8\"/>"
                                                          "<use href=\"#r\" x=\"16\"/><use href=\"#r\" x=\"24\" style=\"fill:url(#b)\"/>") << true;
    }
    void aHostileSvgIconIsRefused() {
        QFETCH(QByteArray, svg);
        QFETCH(bool, accepted);
        const QByteArray fifo = QFile::encodeName(xdg("fx/pipe.png"));
        ::unlink(fifo.constData());
        QCOMPARE(::mkfifo(fifo.constData(), 0600), 0);
        // should anything open the FIFO to read it, it is let go after a moment (a failure then, not a hung test)
        std::atomic<bool> over{false}, opened{false};
        std::thread rescue([&] {
            while(!over) {
                const int fd = ::open(fifo.constData(), O_WRONLY | O_NONBLOCK);
                if(fd >= 0) { opened = true; ::close(fd); }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        });
        const QString file = xdg("fx/hostile.svg");
        put(file, svg);
        ExplorerLibraries::Library library;
        QString error;
        const bool got = ExplorerLibraries::readIcon(file, library, &error);
        if(got && accepted) QVERIFY(redPixels(ExplorerLibraries::iconOf(library).pixmap(32, 32).toImage()) > 100);
        over = true;
        rescue.join();
        QVERIFY2(!opened, "a file named inside the picture was opened");
        QCOMPARE(got, accepted);

        // the same content already stored in the profile (edited by hand, or accepted by an older version) is not drawn either
        const QString state = xdg("fx/hostile-state");
        QDir(state).removeRecursively();
        put(state + u"/library-icons/icon-0123456789ab.svg"_s, svg);
        put(state + u"/libraries.json"_s, R"({"version":1,"libraries":{"music":{"icon":"icon-0123456789ab.svg"}}})");
        ExplorerLibraries::setDirectoryForTests(state);
        const bool drawn = !ExplorerLibraries::customIcon(ExplorerLibraries::Music).isNull();
        ExplorerLibraries::setDirectoryForTests(QString());
        QCOMPARE(drawn, accepted);
    }

    void theStoreIsAtomicAndToleratesAnyFile() {
        const QString dir = xdg("fx/profile");
        QDir().mkpath(dir);
        const auto restore = qScopeGuard([&] { ExplorerLibraries::setDirectoryForTests(QString()); });
        using L = ExplorerLibraries;
        const QList<QByteArray> broken{QByteArray(), "{", "[]", "null", "{\"order\":7,\"libraries\":[1,2]}",
            "{\"order\":[\"videos\",\"videos\",\"nothing\",3],\"libraries\":{\"downloads\":{\"path\":\"relative/x\",\"visible\":\"no\",\"icon\":\"../../etc/passwd\"}}}",
            QByteArray(200 * 1024, '[')};
        for(const QByteArray& text : broken) {
            put(dir + u"/libraries.json"_s, text);
            L::setDirectoryForTests(dir);
            QCOMPARE(L::path(L::Downloads), xdg("Downloads"));
            QCOMPARE(L::instance()->state().order.size(), L::kCount);
            QVERIFY(!L::hasCustomIcons());
            QVERIFY(!L::instance()->state().libraries[L::Downloads].shown.has_value());
        }
        // what was written is read back by a new instance; an icon file that vanished falls back to the standard icon
        QFile::remove(dir + u"/libraries.json"_s);
        L::setDirectoryForTests(dir);
        L::State s = L::instance()->state();
        s.libraries[L::Music].path = xdg("fx/Musicas2");
        s.libraries[L::Music].shown = false;
        s.order.move(0, 5);
        QString error;
        QVERIFY(L::readIcon([&] { put(xdg("fx/red.svg"), svgOf("#ff0000")); return xdg("fx/red.svg"); }(), s.libraries[L::Music], &error));
        L::instance()->apply(s);
        QCOMPARE(QDir(dir).entryList({u"*.json*"_s}, QDir::Files), QStringList{u"libraries.json"_s});   // no temporary file left
        L::setDirectoryForTests(dir);
        QCOMPARE(L::path(L::Music), xdg("fx/Musicas2"));
        QCOMPARE(L::instance()->state().order, s.order);
        QCOMPARE(L::instance()->state().libraries[L::Music].shown, std::optional<bool>(false));
        QVERIFY(L::hasCustomIcons());
        QVERIFY(redPixels(L::customIcon(L::Music).pixmap(32, 32).toImage()) > 500);
        QVERIFY(QDir(dir + u"/library-icons"_s).removeRecursively());
        L::setDirectoryForTests(dir);
        QVERIFY(!L::hasCustomIcons());
        QCOMPARE(L::path(L::Music), xdg("fx/Musicas2"));
    }

    // Two programs of one profile (two primary processes): what this one writes keeps what the other one chose since it started.
    void aWriteKeepsWhatAnotherProcessChose() {
        const QString dir = xdg("fx/two-profile"), other = xdg("fx/two-other");
        QDir(dir).removeRecursively();
        QDir(other).removeRecursively();
        QDir().mkpath(dir);
        const auto restore = qScopeGuard([&] { ExplorerLibraries::setDirectoryForTests(QString()); });
        using L = ExplorerLibraries;
        L::setDirectoryForTests(dir);   // this process has read the (empty) profile
        // the other process: a moved library with a picture of its own, a new order (written as that process would)
        put(dir + u"/library-icons/icon-0123456789ab.svg"_s, svgOf("#ff0000"));
        put(dir + u"/libraries.json"_s, "{\"version\":1,\"order\":[\"videos\",\"downloads\",\"documents\",\"pictures\",\"music\",\"desktop\"],"
                                        "\"libraries\":{\"downloads\":{\"path\":\"" + QFile::encodeName(xdg("fx/Baixados")) + "\",\"icon\":\"icon-0123456789ab.svg\"}}}");
        L::instance()->setShown(L::Music, false);
        L::State next = L::instance()->state();
        next.libraries[L::Documents].path = xdg("fx/Outra");
        L::instance()->apply(next);
        const auto check = [&] {
            L::setDirectoryForTests(dir);
            const L::State s = L::instance()->state();
            QCOMPARE(L::path(L::Downloads), xdg("fx/Baixados"));
            QCOMPARE(L::path(L::Documents), xdg("fx/Outra"));
            QCOMPARE(s.libraries[L::Music].shown, std::optional<bool>(false));
            QCOMPARE(s.order.first(), L::Videos);
            QVERIFY2(!L::customIcon(L::Downloads).isNull(), "the picture the other process stored was deleted");
        };
        check();
        // back to the standard Documents folder here: the file stays, with what the other one has in it
        next = L::instance()->state();
        next.libraries[L::Documents].path.clear();
        L::instance()->apply(next);
        L::setDirectoryForTests(dir);
        QCOMPARE(L::path(L::Documents), xdg("Documents"));
        QCOMPARE(L::path(L::Downloads), xdg("fx/Baixados"));
    }

    // Alt + a letter must mean one control of the page and of the dialog's buttons (Alt+C was both "move up" and "cancel")
    void accessKeysOfTheLibrariesPageAreUnique_data() {
        QTest::addColumn<bool>("en");
        QTest::newRow("source") << false;
        QTest::newRow("english") << true;
    }
    void accessKeysOfTheLibrariesPageAreUnique() {
        QFETCH(bool, en);
        QTranslator english;
        QVERIFY(english.load(u"pcmanfm-qt_en"_s, QStringLiteral(APP_QM_DIR)));
        if(en) QCoreApplication::installTranslator(&english);
        const auto remove = qScopeGuard([&] { if(en) QCoreApplication::removeTranslator(&english); });
        openPrefs();
        select("documents");
        // the dialog's own buttons as a desktop theme names them (GTK: "_OK", "_Cancel", "_Apply"; none without a theme, as in this test)
        auto* box = dialog_->findChild<QDialogButtonBox*>();
        QVERIFY(box);
        box->button(QDialogButtonBox::Ok)->setText(u"&OK"_s);
        box->button(QDialogButtonBox::Cancel)->setText(u"&Cancel"_s);
        QMap<QKeySequence, QStringList> keys;
        for(QAbstractButton* b : dialog_->findChildren<QAbstractButton*>())
            if(const auto key = QKeySequence::mnemonic(b->text()); b->isVisible() && !key.isEmpty()) keys[key] << b->text();
        for(QLabel* l : dialog_->findChildren<QLabel*>())
            if(const auto key = QKeySequence::mnemonic(l->text()); l->isVisible() && l->buddy() && !key.isEmpty()) keys[key] << l->text();
        QStringList clashes;
        for(auto it = keys.cbegin(); it != keys.cend(); ++it)
            if(it.value().size() > 1) clashes << it.key().toString() + u": "_s + it.value().join(u" / "_s);
        QVERIFY2(keys.size() >= 6, "no access keys found");
        QVERIFY2(clashes.isEmpty(), qPrintable(clashes.join(u"; "_s)));
        dialog_->close();
    }

    // A chosen folder that takes a moment (a disk spinning up) opens by itself when it answers, unless the tab went elsewhere meanwhile.
    void aSlowChosenFolderOpensWhenItAnswers() {
        ExplorerLibraries::State next;
        next.libraries[ExplorerLibraries::Documents].path = xdg("fx/Outra");
        ExplorerLibraries::instance()->apply(next);
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        const auto restore = qScopeGuard([] { explorerSetProbeDelayForTests(0); });
        explorerSetProbeDelayForTests(700);
        QElapsedTimer clock;
        clock.start();
        clickNav(w, u"Documentos"_s);
        QTest::qWait(50);
        QVERIFY2(clock.elapsed() < 600, "the click waited for the folder");
        QCOMPARE(pathOf(w), xdg("fx"));
        QTRY_COMPARE_WITH_TIMEOUT(pathOf(w), xdg("fx/Outra"), 4000);
        // gone elsewhere before the answer: stays there
        w->chdir(Fm::FilePath::fromLocalPath(QFile::encodeName(xdg("fx")).constData()));
        QTRY_COMPARE(pathOf(w), xdg("fx"));
        clickNav(w, u"Documentos"_s);
        QTest::qWait(50);
        w->chdir(Fm::FilePath::fromLocalPath(QFile::encodeName(xdg("Downloads")).constData()));
        QTest::qWait(1200);
        QCOMPARE(pathOf(w), xdg("Downloads"));
        // a new tab shows This PC meanwhile and then the folder
        w->addTab(Fm::FilePath::fromLocalPath(QFile::encodeName(xdg("fx/Outra")).constData()));
        QCOMPARE(pathOf(w), u"computer:///"_s);
        QTRY_COMPARE_WITH_TIMEOUT(pathOf(w), xdg("fx/Outra"), 4000);
    }

    // ---- the rows of the list: room between the check boxes (geometry and pixels) ----
    void theCheckBoxesOfTheListDoNotTouch_data() {
        QTest::addColumn<double>("scale");
        QTest::addColumn<bool>("dark");
        QTest::newRow("100-light") << 1.0 << false;
        QTest::newRow("100-dark") << 1.0 << true;
        QTest::newRow("150-light") << 1.5 << false;
    }
    void theCheckBoxesOfTheListDoNotTouch() {
        QFETCH(double, scale);
        QFETCH(bool, dark);
        const QPalette original = QApplication::palette();
        const QFont font = QApplication::font();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); QApplication::setFont(font); });
        if(dark) {
            QPalette p = original;
            for(const auto role : {QPalette::Window, QPalette::Base, QPalette::Button, QPalette::AlternateBase}) p.setColor(role, QColor(0x20, 0x20, 0x20));
            for(const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(role, QColor(0xf5, 0xf5, 0xf5));
            QApplication::setPalette(p);
        }
        QFont bigger = font;
        bigger.setPointSizeF(font.pointSizeF() * scale);
        QApplication::setFont(bigger);
        openPrefs();
        toggle("music");   // one empty box among the full ones
        list()->setCurrentItem(nullptr);
        list()->clearSelection();
        QTest::qWait(80);
        const QImage image = list()->viewport()->grab().toImage();
        QCOMPARE(image.devicePixelRatio(), 1.0);
        // the lines of `area` that have ink (pixels away from the background of the row, sampled at the right end)
        const auto inkRows = [&](const QRect& area, const QRect& row) {
            int top = -1, bottom = -1;
            for(int y = row.top(); y <= row.bottom(); ++y) {
                const int bg = qGray(image.pixel(image.width() - 2, y));
                for(int x = area.left(); x <= area.right(); ++x)
                    if(qAbs(qGray(image.pixel(x, y)) - bg) > 24) { if(top < 0) top = y; bottom = y; break; }
            }
            return std::pair<int, int>(top, bottom);
        };
        const int textHeight = list()->fontMetrics().height();
        int lastBottom = -1;
        QStringList problems;
        for(int r = 0; r < list()->topLevelItemCount(); ++r) {
            QTreeWidgetItem* it = list()->topLevelItem(r);
            const QByteArray key = it->data(0, Qt::UserRole).toString().toLatin1();
            const QRect row = list()->visualItemRect(it);
            const QRect box = checkBoxOf(key.constData());
            const auto ink = inkRows(box, row);
            QVERIFY2(ink.first >= 0, "no check box drawn");
            const double middle = (row.top() + row.bottom()) / 2.0;
            if(row.height() < qMax(30, textHeight + 12)) problems << u"row %1 is %2 px high (text %3 px)"_s.arg(r).arg(row.height()).arg(textHeight);
            if(row.height() > textHeight * 2 + 16) problems << u"row %1 is %2 px high: too much"_s.arg(r).arg(row.height());
            if(lastBottom >= 0 && ink.first - lastBottom - 1 < 8) problems << u"only %1 px between the boxes of rows %2 and %3"_s.arg(ink.first - lastBottom - 1).arg(r - 1).arg(r);
            if(qAbs((ink.first + ink.second) / 2.0 - middle) > 1.5) problems << u"box of row %1 is off centre by %2"_s.arg(r).arg((ink.first + ink.second) / 2.0 - middle);
            const QRect icon(box.right() + 4, row.top(), list()->iconSize().width() + 4, row.height());
            const auto picture = inkRows(icon, row);
            if(qAbs((picture.first + picture.second) / 2.0 - middle) > 2) problems << u"icon of row %1 is off centre by %2"_s.arg(r).arg((picture.first + picture.second) / 2.0 - middle);
            const auto words = inkRows(QRect(icon.right() + 4, row.top(), 40, row.height()), row);
            if(qAbs((words.first + words.second) / 2.0 - middle) > 3.5) problems << u"text of row %1 is off centre by %2"_s.arg(r).arg((words.first + words.second) / 2.0 - middle);
            lastBottom = ink.second;
        }
        shot(dialog_, u"rows-%1-%2"_s.arg(int(scale * 100)).arg(dark ? u"dark"_s : u"light"_s));
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u"; "_s)));
        // six rows, no scroll bar
        QVERIFY(list()->visualItemRect(list()->topLevelItem(5)).bottom() < list()->viewport()->height());
        dialog_->close();
    }

    // ---- a name of the user's own for a library (what is shown; the folder on disk keeps its name) ----
    void aNewNameCountsOnlyAfterApplyAndShowsOnEverySurface() {
        put(xdg("Documents/carta.txt"), "x");
        auto* w = openWindow(xdg("fx"));
        auto* other = openWindow(xdg("fx"));
        QVERIFY(w && other);
        openPrefs();
        typeName("documents", u"Trabalho"_s);
        QCOMPARE(item("documents")->text(0), u"Trabalho"_s);
        QTest::qWait(100);
        QCOMPARE(libraryRows(w), kDefaultRows);   // not yet
        press(QDialogButtonBox::Cancel);
        QCOMPARE(libraryRows(w), kDefaultRows);
        QVERIFY(!QFile::exists(jsonPath()));
        go(other, xdg("Documents"));   // a tab already in the folder follows
        openPrefs();
        typeName("documents", u"Trabalho"_s);
        press(QDialogButtonBox::Apply);
        dialog_->close();
        QCOMPARE(storedNames(), QStringList{u"documents=Trabalho"_s});
        const QStringList rows{u"Downloads"_s, u"Trabalho"_s, u"Imagens"_s, u"Vídeos"_s, u"Área de Trabalho"_s};
        QTRY_COMPARE(libraryRows(w), rows);
        QTRY_COMPARE(libraryRows(other), rows);
        QTRY_COMPARE(tabText(other), u"Trabalho"_s);
        QTRY_COMPARE(other->windowTitle(), u"Trabalho"_s);
        QCOMPARE(tabBar(other)->tabText(tabBar(other)->currentIndex()), u"Trabalho"_s);
        QTRY_VERIFY2(searchHint(other).contains(u"Trabalho"_s), qPrintable(searchHint(other)));
        auto* later = openWindow(xdg("fx"));
        QCOMPARE(libraryRows(later), rows);
        clickNav(w, u"Trabalho"_s);
        QTRY_COMPARE(pathOf(w), xdg("Documents"));   // the same folder, which keeps its name on disk
        QTRY_COMPARE(tabText(w), u"Trabalho"_s);
        QTRY_COMPARE(nav(w)->currentIndex().data().toString(), u"Trabalho"_s);
        QVERIFY(QDir(xdg("Documents")).exists() && !QDir(xdg("Trabalho")).exists());
        // the details pane titles the folder with the name, and the location column of Home says it
        auto* details = w->findChild<ExplorerDetailsPane*>();
        QVERIFY(details);
        details->setPaneVisible(true);
        QTRY_VERIFY2(details->paintedTexts().join(u' ').contains(u"Trabalho"_s), qPrintable(details->paintedTexts().join(u'|')));
        QCOMPARE(explorerHomeLocationText(xdg("Documents")), u"Trabalho"_s);
        // the properties of the folder
        {
            auto info = w->currentPage()->folder()->info();
            QVERIFY(info);
            QPointer<QDialog> properties = showExplorerProperties(info, w);
            QTRY_VERIFY2(properties->windowTitle().contains(u"Trabalho"_s), qPrintable(properties->windowTitle()));
            delete properties.data();
        }
        // the places list of the address bar and "Send to"
        const QStringList places = placesList(w);
        QVERIFY2(places.contains(u"Trabalho"_s) && !places.contains(u"Documentos"_s), qPrintable(places.join(u'|')));
        const QStringList send = sendToRows(w, xdg("Documents/carta.txt"));
        QVERIFY2(send.contains(u"Trabalho"_s) && !send.contains(u"Documentos"_s), qPrintable(send.join(u'|')));
        // Home: the tile of the library, and the listing of the personal folder shows the folder by its real name
        w->chdir(Fm::FilePath::fromUri("home:///"));
        QTRY_VERIFY(w->currentPage()->isHomePage());
        QTRY_VERIFY2(homeTileNames(w).contains(u"Trabalho"_s), qPrintable(homeTileNames(w).join(u'|')));
        QVERIFY(!homeTileNames(w).contains(u"Documentos"_s));
        go(w, home_);
        QAbstractItemModel* files = w->currentPage()->folderView()->childView()->model();
        const auto listed = [&] {
            QStringList out;
            for(int r = 0; r < files->rowCount(); ++r) out << files->index(r, 0).data().toString();
            return out;
        };
        QTRY_VERIFY(listed().contains(u"Documents"_s));
        QVERIFY(!listed().contains(u"Trabalho"_s));
    }

    void aNewNameReachesTheAddressAndTheSaveDialog() {
        rename("documents", u"Trabalho"_s);
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        // typing the name in the address bar goes to the folder of the library: the new one and the usual one
        for(const QString& typed : {u"Trabalho"_s, u"trabalho"_s, u"Documentos"_s}) {
            go(w, xdg("fx"));
            QTest::keyClick(w, Qt::Key_L, Qt::ControlModifier);
            QTest::qWait(200);
            auto* edit = qobject_cast<QLineEdit*>(QApplication::focusWidget());
            QVERIFY2(edit, "no address editor");
            edit->selectAll();
            QTest::keyClicks(edit, typed);
            QTest::keyClick(edit, Qt::Key_Return);
            QTRY_COMPARE(pathOf(w), xdg("Documents"));
        }
        // the dialog of "Open / Save": its pane and "Search in ..."
        ExplorerFileDialog d(nullptr, u"Salvar como"_s, xdg("Documents"));
        d.show();
        QVERIFY(QTest::qWaitForWindowExposed(&d));
        QTest::qWait(300);
        const auto dialogTexts = [&] {
            QStringList out;
            auto* tree = d.findChild<QTreeView*>(u"explorerNavTree"_s);
            for(int r = 0; tree && r < tree->model()->rowCount(); ++r) out << tree->model()->index(r, 0).data().toString();
            for(QLineEdit* e : d.findChildren<QLineEdit*>()) if(!e->placeholderText().isEmpty()) out << e->placeholderText();
            return out.join(u'|');
        };
        QVERIFY2(dialogTexts().contains(u"|Trabalho|"_s) && dialogTexts().contains(u"Pesquisar em Trabalho"_s), qPrintable(dialogTexts()));
        // renamed while the dialog is open
        ExplorerLibraries::State next = ExplorerLibraries::instance()->state();
        rename("documents", u"Obras"_s);
        QTRY_VERIFY2(dialogTexts().contains(u"|Obras|"_s) && dialogTexts().contains(u"Pesquisar em Obras"_s), qPrintable(dialogTexts()));
    }

    // ".", ".." and "~" typed in the address bar are paths: a library that was given such a name does not take them over
    void aNameNeverTakesOverPathSyntax() {
        QDir().mkpath(xdg("fx/Outra/dentro"));
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        for(const QString& name : {u".."_s, u"."_s, u"~"_s}) {
            ExplorerLibraries::State state = ExplorerLibraries::instance()->state();
            state.libraries[ExplorerLibraries::Documents].name = name;
            ExplorerLibraries::instance()->apply(state);
            QCOMPARE(ExplorerLibraries::folderForTypedName(name), QString());
        }
        // real typing: ".." still goes to the parent
        ExplorerLibraries::State state = ExplorerLibraries::instance()->state();
        state.libraries[ExplorerLibraries::Documents].name = u".."_s;
        ExplorerLibraries::instance()->apply(state);
        go(w, xdg("fx/Outra/dentro"));
        QTest::keyClick(w, Qt::Key_L, Qt::ControlModifier);
        QTest::qWait(200);
        auto* edit = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        QVERIFY2(edit, "no address editor");
        edit->selectAll();
        QTest::keyClicks(edit, u".."_s);
        QTest::keyClick(edit, Qt::Key_Return);
        QTest::qWait(400);
        QVERIFY2(pathOf(w) != xdg("Documents"), "\"..\" opened the library of that name instead of the parent folder");
    }

    // A reset from another process of the profile reloads the open Preferences, and it can arrive while the page's own chooser is up: the chooser
    // is a child of the page, on the stack of the call that opened it
    void aReloadWhileAChooserIsOpenDoesNotCrash_data() {
        QTest::addColumn<QByteArray>("opener");
        QTest::newRow("folder") << QByteArray("libraryBrowse");
        QTest::newRow("icon") << QByteArray("libraryIcon");
    }
    void aReloadWhileAChooserIsOpenDoesNotCrash() {
        QFETCH(QByteArray, opener);
        put(xdg("fx/novo.svg"), svgOf("#ff0000"));
        openPrefs();
        select("downloads");
        int asked = 0;
        ExplorerFileDialog::setScriptForTesting([&](ExplorerFileDialog& d) {
            ++asked;
            dialog_->reloadControls();   // what ExplorerResetDefaults does to an open Preferences window
            if(opener == "libraryIcon") { d.setDirectory(xdg("fx")); d.selectFile(u"novo.svg"_s); }
            else d.setDirectory(xdg("fx/Baixados"));
            d.accept();
        });
        click(opener.constData());
        ExplorerFileDialog::setScriptForTesting({});
        QCOMPARE(asked, 1);
        QTest::qWait(150);
        // one page is left, the new one: what the old chooser answered went with the old page
        QCOMPARE(dialog_->findChildren<QTreeWidget*>(u"librariesList"_s).size(), 1);
        QCOMPARE(dialog_->findChildren<QLineEdit*>(u"libraryName"_s).size(), 1);
        select("downloads");
        QCOMPARE(shownPath(), xdg("Downloads"));
        press(QDialogButtonBox::Ok);
        QVERIFY(!QFile::exists(jsonPath()));
    }

    void theDesktopNameShowsInUpMenuAndPlaces() {
        put(xdg("Desktop/nota.txt"), "x");
        auto* w = openWindow(xdg("Desktop"));
        QVERIFY(w);
        rename("desktop", u"Mesa & Cia"_s);
        QTRY_COMPARE(tabText(w), u"Mesa & Cia"_s);
        QCOMPARE(tabBar(w)->tabText(tabBar(w)->currentIndex()), u"Mesa && Cia"_s);
        const QString tip = upTip(w);
        QVERIFY2(tip.contains(u"\"Mesa & Cia\""_s), qPrintable(tip));
        auto* desktop = w->findChild<QAction*>(u"actionDesktop"_s);
        QVERIFY(desktop);
        QCOMPARE(desktop->text(), u"Mesa && Cia"_s);
        const QStringList send = sendToRows(w, xdg("Desktop/nota.txt"));
        QVERIFY2(send.filter(u"Mesa && Cia ("_s).size() == 1, qPrintable(send.join(u'|')));
        QVERIFY(placesList(w).contains(u"Mesa & Cia"_s));
        // back to the usual name, live
        rename("desktop", QString());
        QCOMPARE(desktop->text(), u"&Desktop"_s);
        QVERIFY2(upTip(w).contains(u"\"Desktop\""_s), qPrintable(upTip(w)));
    }

    void emptyUsualAndRefusedNames() {
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        rename("documents", u"Trabalho"_s);
        // emptied: the usual name, and nothing about names in the file
        rename("documents", QString());
        QTRY_COMPARE(libraryRows(w), kDefaultRows);
        QCOMPARE(storedNames(), QStringList());
        // typing the usual name stores nothing: it keeps following the language
        rename("documents", u"  Documentos "_s);
        QCOMPARE(storedNames(), QStringList());
        QVERIFY(!QFile::exists(jsonPath()));
        // refused, with a warning: a slash, a line break, the name of another library (also in other letters' case)
        openPrefs();
        typeName("documents", u"Meus/Docs"_s);
        QVERIFY2(nameWarning().contains(u"/"_s), "no warning for a name with a slash");
        QCOMPARE(item("documents")->text(0), u"Documentos"_s);
        press(QDialogButtonBox::Ok);
        QVERIFY2(dialog_ && dialog_->isVisible(), "OK closed the window over a refused name");
        QCOMPARE(libraryRows(w), kDefaultRows);
        for(const QString& bad : {u"Downloads"_s, u"downloads"_s, u"imagens"_s}) {
            typeName("documents", bad);
            QVERIFY2(!nameWarning().isEmpty(), qPrintable(bad));
            QCOMPARE(item("documents")->text(0), u"Documentos"_s);
        }
        press(QDialogButtonBox::Apply);
        QCOMPARE(storedNames(), QStringList());
        typeName("documents", u"Um"_s);
        QCOMPARE(nameWarning(), QString());
        QApplication::clipboard()->setText(u"Duas\nLinhas"_s);
        nameField()->selectAll();
        nameField()->paste();
        if(nameField()->text().contains(u'\n')) QVERIFY2(!nameWarning().isEmpty(), "a line break was taken into a name");
        nameField()->selectAll();
        nameField()->insert(u"A"_s + QChar(0x2028) + u"B"_s);
        QVERIFY2(!nameWarning().isEmpty(), "a line separator was taken into a name");
        // a name that another one has because it was just renamed: also refused; the freed usual name is free
        typeName("documents", u"Trabalho"_s);
        typeName("music", u"Trabalho"_s);
        QVERIFY(!nameWarning().isEmpty());
        typeName("music", u"Documentos"_s);
        QCOMPARE(nameWarning(), QString());
        // ... and then "restore this library" must not make two of them
        select("documents");
        click("libraryRestoreItem");
        QVERIFY2(!nameWarning().isEmpty(), "two libraries called Documentos");
        QCOMPARE(item("documents")->text(0), u"Trabalho"_s);
        dialog_->close();
    }

    // the name typed here is given to another library (by another process) before OK: never two libraries of one name
    void aNameTakenMeanwhileIsNotDuplicated() {
        openPrefs();
        typeName("documents", u"Cofre"_s);
        ExplorerLibraries::State other = ExplorerLibraries::instance()->state();
        other.libraries[ExplorerLibraries::Music].name = u"Cofre"_s;
        ExplorerLibraries::instance()->apply(other);
        press(QDialogButtonBox::Ok);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Music), u"Cofre"_s);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Documents), u"Documentos"_s);
    }

    void f2RenamesAndEnterAndEscStayInTheWindow() {
        openPrefs();
        select("pictures");
        QTest::keyClick(list(), Qt::Key_F2);
        QVERIFY2(nameField() && nameField()->hasFocus() && nameField()->selectedText() == u"Imagens"_s, "F2 on the list does not start renaming");
        QTest::keyClicks(nameField(), u"Fotos"_s);
        QTest::keyClick(nameField(), Qt::Key_Return);
        QVERIFY2(dialog_ && dialog_->isVisible(), "Enter in the name closed Preferences");
        QVERIFY(list()->hasFocus());
        QCOMPARE(item("pictures")->text(0), u"Fotos"_s);
        QTest::keyClick(list(), Qt::Key_F2);
        QTest::keyClicks(nameField(), u"Outra coisa"_s);
        QTest::keyClick(nameField(), Qt::Key_Escape);
        QVERIFY2(dialog_ && dialog_->isVisible(), "Esc in the name closed Preferences");
        QCOMPARE(item("pictures")->text(0), u"Fotos"_s);
        QCOMPARE(nameField()->text(), u"Fotos"_s);
        press(QDialogButtonBox::Ok);
        QCOMPARE(storedNames(), QStringList{u"pictures=Fotos"_s});
    }

    void restoreBringsTheUsualNamesBack() {
        auto* w = openWindow(xdg("fx"));
        rename("documents", u"Trabalho"_s);
        rename("pictures", u"Fotos"_s);
        openPrefs();
        select("documents");
        click("libraryRestoreItem");
        QCOMPARE(item("documents")->text(0), u"Documentos"_s);
        QCOMPARE(item("pictures")->text(0), u"Fotos"_s);
        press(QDialogButtonBox::Apply);
        QCOMPARE(storedNames(), QStringList{u"pictures=Fotos"_s});
        click("libraryRestoreAll");
        QTest::qWait(150);
        QCOMPARE(boxes().size(), 1);
        QVERIFY2(boxes().first()->spec().text.contains(u"nome"_s), qPrintable(boxes().first()->spec().text));
        answer(u"Restaurar"_s);
        QCOMPARE(item("pictures")->text(0), u"Imagens"_s);
        press(QDialogButtonBox::Ok);
        QTRY_COMPARE(libraryRows(w), kDefaultRows);
        QVERIFY(!QFile::exists(jsonPath()));
    }

    void aNameStaysAndTheUsualOnesFollowTheLanguage() {
        rename("documents", u"Trabalho"_s);
        QTranslator english;
        QVERIFY(english.load(u"pcmanfm-qt_en"_s, QStringLiteral(APP_QM_DIR)));
        QCoreApplication::installTranslator(&english);
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&english); });
        auto* w = openWindow(xdg("fx"));
        QVERIFY(navRow(w, u"Trabalho"_s).isValid());
        QVERIFY(navRow(w, u"Pictures"_s).isValid());
    }

    void theNameIsReadBackAndABadOneInTheFileIsDropped() {
        const QString dir = xdg("fx/names-profile");
        QDir(dir).removeRecursively();
        const auto restore = qScopeGuard([&] { ExplorerLibraries::setDirectoryForTests(QString()); });
        put(dir + u"/libraries.json"_s, "{\"version\":1,\"libraries\":{\"documents\":{\"name\":\"Trabalho\"},\"music\":{\"name\":\"a/b\"},"
                                        "\"videos\":{\"name\":\"x\\ny\"},\"pictures\":{\"name\":\"   \"},\"downloads\":{\"name\":7}}}");
        ExplorerLibraries::setDirectoryForTests(dir);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Documents), u"Trabalho"_s);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Music), u"Músicas"_s);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Videos), u"Vídeos"_s);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Pictures), u"Imagens"_s);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Downloads), u"Downloads"_s);
    }

    // a second program of the same profile renames: the windows of this one follow by themselves
    void anotherProcessOfTheProfileIsFollowed() {
        rename("pictures", u"Fotos"_s);   // the folder of the profile exists and is watched from here on
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        go(w, xdg("Documents"));
        QProcess other;
        other.setProcessChannelMode(QProcess::ForwardedChannels);
        other.start(QCoreApplication::applicationFilePath(), {u"--rename-as-another-program"_s, u"documents"_s, u"De Fora"_s});
        QVERIFY(other.waitForFinished(30000));
        QCOMPARE(other.exitCode(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(navRow(w, u"De Fora"_s).isValid(), 8000);
        QTRY_COMPARE(tabText(w), u"De Fora"_s);
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Pictures), u"Fotos"_s);
    }

    void renameOnAPaneRowChangesOnlyTheShownName_data() {
        QTest::addColumn<bool>("classic");
        QTest::newRow("classic menu") << true;
        QTest::newRow("Windows 11 menu") << false;
    }
    void renameOnAPaneRowChangesOnlyTheShownName() {
        QFETCH(bool, classic);
        const bool before = app()->settings().classicContextMenu();
        const auto restore = qScopeGuard([&] { app()->settings().setClassicContextMenu(before); app()->settings().save(); });
        app()->settings().setClassicContextMenu(classic);
        app()->settings().save();
        put(xdg("Documents/carta.txt"), "x");
        auto* w = openWindow(xdg("fx"));
        auto* other = openWindow(xdg("fx"));
        QVERIFY(w && other);
        w->activateWindow();
        QTest::qWait(150);
        const QStringList disk = foldersOnDisk();
        NoFileBox guard;
        QVERIFY2(clickRename(paneMenu(w, u"Documentos"_s)), "the menu of a library row has no Rename");
        QLineEdit* editor = renameEditor(w);
        QVERIFY2(editor && editor->hasFocus(), "Rename opens no editor");
        QCOMPARE(editor->text(), u"Documentos"_s);
        QCOMPARE(editor->selectedText(), u"Documentos"_s);
        // over the label of its row
        const QRect row = paneContent(w, paneRow(w, u"Documentos"_s));
        const QRect box(editor->mapTo(w, QPoint()), editor->size());
        const QRect wanted(paneOf(w)->viewport()->mapTo(w, row.topLeft()), row.size());
        QVERIFY2(qAbs(box.center().y() - wanted.center().y()) <= 2 && box.left() >= wanted.left() + 24 && box.right() <= wanted.right() + 1,
                 qPrintable(u"editor %1,%2 %3x%4 row %5,%6 %7x%8"_s.arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height()).arg(wanted.x()).arg(wanted.y()).arg(wanted.width()).arg(wanted.height())));
        type(u"Trabalho"_s);
        shot(w, classic ? u"rename-pane-classic"_s : u"rename-pane-modern"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(!renameEditor(w));
        QTRY_VERIFY(paneRow(w, u"Trabalho"_s).isValid());
        QTRY_VERIFY(paneRow(other, u"Trabalho"_s).isValid());
        QCOMPARE(storedNames(), QStringList{u"documents=Trabalho"_s});
        QCOMPARE(foldersOnDisk(), disk);   // nothing renamed on the disk
        QVERIFY(QFile::exists(xdg("Documents/carta.txt")));
        QCOMPARE(guard.seen, 0);
        // emptied: the usual name again
        QVERIFY(clickRename(paneMenu(w, u"Trabalho"_s)));
        key(Qt::Key_Delete);
        key(Qt::Key_Return);
        QTRY_VERIFY(paneRow(w, u"Documentos"_s).isValid());
        QCOMPARE(storedNames(), QStringList());
        QCOMPARE(foldersOnDisk(), disk);
        // a row that is no library has what it had: no Rename
        for(const QString& plain : {u"Início"_s, u"Este Computador"_s}) {
            QMenu* menu = paneMenu(w, plain);
            QVERIFY2(menu, qPrintable(plain));
            QVERIFY2(!offersRename(menu), qPrintable(plain));
            menu->close();
        }
    }

    void everyLibraryRowOfThePaneOffersRename() {
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        w->activateWindow();
        QTest::qWait(150);
        ExplorerLibraries::State all = ExplorerLibraries::instance()->state();
        const ExplorerLibraries::State before = all;
        const bool noMusic = !QDir(xdg("Music")).exists();   // a row needs its folder
        if(noMusic) QVERIFY(QDir().mkpath(xdg("Music")));
        const auto restore = qScopeGuard([&] {
            ExplorerLibraries::instance()->apply(before);
            if(noMusic) QDir().rmdir(xdg("Music"));
        });
        for(auto& library : all.libraries) library.shown = true;
        ExplorerLibraries::instance()->apply(all);
        QTRY_VERIFY(paneRow(w, u"Músicas"_s).isValid());
        int rows = 0;
        for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
            const QString name = ExplorerLibraries::name(ExplorerLibraries::Id(i));
            if(!paneRow(w, name).isValid()) continue;
            ++rows;
            QMenu* menu = paneMenu(w, name);
            QVERIFY2(menu, qPrintable(name));
            const bool offered = offersRename(menu);
            menu->close();
            QVERIFY2(offered, qPrintable(name));
        }
        QCOMPARE(rows, int(ExplorerLibraries::kCount));
    }

    void f2OnAPaneRowRenamesTheLibraryNotTheSelectedFile() {
        put(xdg("fx/Outra/alvo.txt"), "x");
        auto* w = openWindow(xdg("fx/Outra"));
        QVERIFY(w);
        w->activateWindow();
        const QStringList disk = foldersOnDisk();
        NoFileBox guard;
        selectInView(w, u"alvo.txt"_s);
        f2OnPane(w, u"Documentos"_s);
        QVERIFY2(renameEditor(w) && renameEditor(w)->hasFocus(), "F2 on a library row of the pane does not rename it");
        type(u"Arquivos"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(paneRow(w, u"Arquivos"_s).isValid());
        QCOMPARE(storedNames(), QStringList{u"documents=Arquivos"_s});
        QCOMPARE(foldersOnDisk(), disk);
        QVERIFY(QFile::exists(xdg("fx/Outra/alvo.txt")));
        QCOMPARE(guard.seen, 0);
        // the command of the menu run on its own (no box of libfm, no file operation)
        explorerNavRunCommand(paneOf(w), int(ExplorerNavMenu::Cmd::Rename), paneRow(w, u"Arquivos"_s));
        QTRY_VERIFY(renameEditor(w));
        QCOMPARE(guard.seen, 0);
        key(Qt::Key_Escape);
        QCOMPARE(foldersOnDisk(), disk);
    }

    // the pane has the keyboard on a row that is no library: F2 must not reach the file selected in the list behind it
    void f2OnAPaneRowThatIsNoLibraryLeavesTheListAlone() {
        put(xdg("fx/Outra/alvo.txt"), "x");
        auto* w = openWindow(xdg("fx/Outra"));
        QVERIFY(w);
        w->activateWindow();
        NoFileBox guard;
        for(const QString& row : {u"Este Computador"_s, u"Início"_s}) {
            selectInView(w, u"alvo.txt"_s);
            f2OnPane(w, row);
            QTest::qWait(150);
            QVERIFY2(QApplication::focusWidget() == paneOf(w), qPrintable(u"F2 on the pane row \""_s + row + u"\" acted on another widget: "_s
                                                                          + (QApplication::focusWidget() ? QString::fromLatin1(QApplication::focusWidget()->metaObject()->className()) : u"none"_s)));
            QVERIFY(!renameEditor(w));
        }
        // Home: the list behind the page keeps nothing F2 could rename
        selectInView(w, u"alvo.txt"_s);
        w->chdir(Fm::FilePath::fromUri("home:///"));
        QTRY_VERIFY(w->currentPage()->isHomePage());
        QTest::qWait(200);
        QVERIFY(w->currentPage()->selectedFiles().empty());
        QCOMPARE(guard.seen, 0);
        QVERIFY(QFile::exists(xdg("fx/Outra/alvo.txt")));
    }

    void theRenameEditorFollowsTheRulesOfTheNameField() {
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        w->activateWindow();
        QTest::qWait(150);
        const QStringList disk = foldersOnDisk();
        QWidget* view = w->currentPage()->folderView()->childView();
        // refused while typing: said, and Enter keeps the editor
        f2OnPane(w, u"Documentos"_s);
        QVERIFY(renameEditor(w));
        type(u"a/b"_s);
        QVERIFY2(renameWarning(w).contains(u"/"_s), "no warning for a slash");
        key(Qt::Key_Return);
        QVERIFY2(renameEditor(w), "Enter left the editor with a refused name");
        QCOMPARE(storedNames(), QStringList());
        renameEditor(w)->selectAll();
        type(u"downloads"_s);
        QVERIFY2(renameWarning(w).contains(u"Downloads"_s), "the name of another library was taken");
        shot(w, u"rename-pane-refused"_s);
        // leaving it with a refused name drops it
        view->setFocus(Qt::MouseFocusReason);
        QTRY_VERIFY(!renameEditor(w));
        QCOMPARE(renameWarning(w), QString());
        QCOMPARE(storedNames(), QStringList());
        // Esc drops what was typed
        f2OnPane(w, u"Documentos"_s);
        type(u"Outro"_s);
        key(Qt::Key_Escape);
        QTRY_VERIFY(!renameEditor(w));
        QCOMPARE(storedNames(), QStringList());
        QVERIFY(paneRow(w, u"Documentos"_s).isValid());
        // leaving with a good name keeps it
        f2OnPane(w, u"Documentos"_s);
        type(u"Cofre"_s);
        view->setFocus(Qt::MouseFocusReason);
        QTRY_VERIFY(!renameEditor(w));
        QCOMPARE(storedNames(), QStringList{u"documents=Cofre"_s});
        // an editor nothing was typed in does not put an old name back over a newer one
        f2OnPane(w, u"Cofre"_s);
        QVERIFY(renameEditor(w));
        ExplorerLibraries::State other = ExplorerLibraries::instance()->state();
        other.libraries[ExplorerLibraries::Documents].name = u"De Fora"_s;
        ExplorerLibraries::instance()->apply(other);
        view->setFocus(Qt::MouseFocusReason);
        QTRY_VERIFY(!renameEditor(w));
        QCOMPARE(ExplorerLibraries::name(ExplorerLibraries::Documents), u"De Fora"_s);
        // typing the usual name stores nothing
        f2OnPane(w, u"De Fora"_s);
        type(u"Documentos"_s);
        key(Qt::Key_Return);
        QCOMPARE(storedNames(), QStringList());
        QCOMPARE(foldersOnDisk(), disk);
    }

    void thePaneOfTheSaveDialogRenamesTheSameWay() {
        ExplorerFileDialog d(nullptr, u"Salvar como"_s, xdg("fx"));
        d.show();
        QVERIFY(QTest::qWaitForWindowExposed(&d));
        d.activateWindow();
        QTest::qWait(400);
        const QStringList disk = foldersOnDisk();
        NoFileBox guard;
        QSignalSpy done(&d, &QDialog::finished);
        QVERIFY2(clickRename(paneMenu(&d, u"Documentos"_s)), "the menu of a library row of the dialog has no Rename");
        QVERIFY(renameEditor(&d) && renameEditor(&d)->hasFocus());
        type(u"Trabalho"_s);
        key(Qt::Key_Return);
        QTest::qWait(150);
        QVERIFY2(d.isVisible() && done.isEmpty(), "Enter in the name answered the dialog");
        QTRY_VERIFY(paneRow(&d, u"Trabalho"_s).isValid());
        f2OnPane(&d, u"Trabalho"_s);
        QVERIFY2(renameEditor(&d), "F2 on the library row of the dialog");
        type(u"Nada"_s);
        key(Qt::Key_Escape);
        QTest::qWait(100);
        QVERIFY2(d.isVisible() && done.isEmpty(), "Esc in the name closed the dialog");
        QCOMPARE(storedNames(), QStringList{u"documents=Trabalho"_s});
        // Enter ends the renaming and nothing else: the row is not opened, the dialog stays where it was
        f2OnPane(&d, u"Trabalho"_s);
        type(u"Obras"_s);
        key(Qt::Key_Return);
        QTest::qWait(250);
        QCOMPARE(d.directoryPath(), xdg("fx"));
        QVERIFY(d.isVisible() && done.isEmpty());
        QCOMPARE(storedNames(), QStringList{u"documents=Obras"_s});
        QCOMPARE(foldersOnDisk(), disk);
        QCOMPARE(guard.seen, 0);
        if(QMenu* menu = paneMenu(&d, u"Este Computador"_s)) { QVERIFY(!offersRename(menu)); menu->close(); }
    }

    void renameOnAHomeTileChangesOnlyTheShownName_data() { renameOnAPaneRowChangesOnlyTheShownName_data(); }
    void renameOnAHomeTileChangesOnlyTheShownName() {
        QFETCH(bool, classic);
        const bool before = app()->settings().classicContextMenu();
        const Fm::FilePath outra = Fm::FilePath::fromLocalPath(QFile::encodeName(xdg("fx/Outra")).constData());
        const auto restore = qScopeGuard([&] {
            app()->settings().setClassicContextMenu(before); app()->settings().save();
            ExplorerQuickAccess::unpin(outra);
        });
        app()->settings().setClassicContextMenu(classic);
        app()->settings().save();
        ExplorerQuickAccess::pin(outra);
        put(xdg("Documents/carta.txt"), "x");
        auto* w = openWindow(xdg("fx"));
        QVERIFY(w);
        w->activateWindow();
        const QStringList disk = foldersOnDisk();
        NoFileBox guard;
        w->chdir(Fm::FilePath::fromUri("home:///"));
        QTRY_VERIFY(w->currentPage()->isHomePage());
        ExplorerHomePage* page = w->currentPage()->homePage();
        QTRY_VERIFY2(tileOf(w, u"Documentos"_s) >= 0 && tileOf(w, u"Outra"_s) >= 0, qPrintable(homeTileNames(w).join(u'|')));
        QTest::qWait(300);
        const auto at = [&](const QString& name) { return page->tileHitRect(tileOf(w, name)).center(); };
        QVERIFY2(clickRename(contextMenuAt(page->viewport(), at(u"Documentos"_s))), "the menu of a library tile has no Rename");
        QVERIFY(renameEditor(w) && renameEditor(w)->hasFocus());
        QCOMPARE(renameEditor(w)->text(), u"Documentos"_s);
        const QRect tile = page->tileHitRect(tileOf(w, u"Documentos"_s));
        const QRect box(renameEditor(w)->mapTo(page->viewport(), QPoint()), renameEditor(w)->size());
        QVERIFY2(tile.contains(box) && box.left() >= tile.left() + 40 && box.bottom() <= tile.center().y() + 4, "the editor is not over the name of the tile");
        type(u"Trabalho"_s);
        shot(w, classic ? u"rename-home-classic"_s : u"rename-home-modern"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(tileOf(w, u"Trabalho"_s) >= 0);
        QCOMPARE(storedNames(), QStringList{u"documents=Trabalho"_s});
        QCOMPARE(foldersOnDisk(), disk);
        // F2 on the selected tile
        QTest::mouseClick(page->viewport(), Qt::LeftButton, {}, at(u"Trabalho"_s));
        QTest::qWait(500);
        QVERIFY(page->hasFocus());
        key(Qt::Key_F2);
        QVERIFY2(renameEditor(w), "F2 on a library tile does not rename it");
        type(u"Pastinha"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(tileOf(w, u"Pastinha"_s) >= 0);
        QCOMPARE(foldersOnDisk(), disk);
        QVERIFY(QFile::exists(xdg("Documents/carta.txt")));
        QCOMPARE(guard.seen, 0);
        // a pinned folder that is no library: as before
        QMenu* menu = contextMenuAt(page->viewport(), at(u"Outra"_s));
        QVERIFY(menu);
        QVERIFY(!offersRename(menu));
        menu->close();
        QTest::mouseClick(page->viewport(), Qt::LeftButton, {}, at(u"Outra"_s));
        QTest::qWait(150);
        key(Qt::Key_F2);
        QVERIFY(!renameEditor(w));
        QCOMPARE(foldersOnDisk(), disk);
    }

    // the folder seen in its parent's listing is a folder: Rename renames it on the disk, as before
    void renameInAFileListingStillRenamesTheFolder() {
        rename("documents", u"Trabalho"_s);
        auto* w = openWindow(home_);
        QVERIFY(w);
        w->activateWindow();
        const auto back = qScopeGuard([&] { if(!QDir(xdg("Documents")).exists()) QDir().rename(xdg("Docs2"), xdg("Documents")); });
        selectInView(w, u"Documents"_s);
        key(Qt::Key_F2);
        QTRY_VERIFY(qobject_cast<QLineEdit*>(QApplication::focusWidget()) || qobject_cast<QTextEdit*>(QApplication::focusWidget()));
        QWidget* editor = QApplication::focusWidget();
        QVERIFY(editor->objectName() != u"libraryRenameEditor"_s);
        QTest::keyClicks(editor, u"Docs2"_s);
        QTest::keyClick(editor, Qt::Key_Return);
        QTRY_VERIFY(QDir(xdg("Docs2")).exists() && !QDir(xdg("Documents")).exists());
        QCOMPARE(storedNames(), QStringList{u"documents=Trabalho"_s});
    }

    void capturesAndTextFit() {
        put(xdg("fx/red.svg"), svgOf("#c62828"));
        openPrefs();
        select("downloads");
        chooseFolder(xdg("fx/Baixados"));
        QCOMPARE(chooseIcon(xdg("fx/red.svg")), QString());
        toggle("music");
        press(QDialogButtonBox::Apply);   // the captures show a moved, a switched-off and a custom library
        dialog_->close();
        const QPalette original = QApplication::palette();
        QTranslator english;
        QVERIFY(english.load(u"pcmanfm-qt_en"_s, QStringLiteral(APP_QM_DIR)));
        for(const bool en : {false, true}) {
            if(en) QCoreApplication::installTranslator(&english);
            for(const bool dark : {false, true}) {
                QPalette p = original;
                if(dark) {
                    for(const auto role : {QPalette::Window, QPalette::Base, QPalette::Button, QPalette::AlternateBase}) p.setColor(role, QColor(role == QPalette::Window ? 0x20 : 0x2b, role == QPalette::Window ? 0x20 : 0x2b, role == QPalette::Window ? 0x20 : 0x2b));
                    for(const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(role, QColor(0xf5, 0xf5, 0xf5));
                }
                QApplication::setPalette(p);
                openPrefs();
                select("downloads");
                const QString tag = (en ? u"en"_s : u"pt"_s) + (dark ? u"-dark"_s : u"-light"_s);
                shot(dialog_, u"page-"_s + tag);
                QCOMPARE(item("music")->checkState(0), Qt::Unchecked);
                QVERIFY2(checkBoxContrast("music") >= 40, qPrintable(tag + u": the empty check box cannot be seen, contrast "_s + QString::number(checkBoxContrast("music"))));
                for(QPushButton* b : dialog_->findChild<QWidget*>(u"librariesPage"_s)->findChildren<QPushButton*>()) {
                    QVERIFY2(b->width() >= b->sizeHint().width(), qPrintable(b->text()));
                    QVERIFY2(b->height() >= b->sizeHint().height(), qPrintable(b->text()));
                }
                if(en) {
                    QWidget* page = dialog_->findChild<QWidget*>(u"librariesPage"_s);
                    QStringList texts;
                    for(QLabel* l : page->findChildren<QLabel*>()) texts << l->text();
                    for(QPushButton* b : page->findChildren<QPushButton*>()) texts << b->text() << b->toolTip();
                    for(int r = 0; r < list()->topLevelItemCount(); ++r) texts << list()->topLevelItem(r)->text(0);
                    texts << list()->headerItem()->text(0) << list()->headerItem()->text(1);
                    const QString all = texts.join(u'|');
                    for(const QString& portuguese : {u"Biblioteca"_s, u"Músicas"_s, u"Vídeos"_s, u"Imagens"_s, u"Ícone"_s, u"Restaurar"_s, u"Mover"_s, u"Pasta"_s, u"ã"_s, u"ç"_s})
                        QVERIFY2(!all.contains(portuguese), qPrintable(portuguese + u" in: "_s + all));
                }
                dialog_->close();
                QTest::qWait(50);
            }
            if(en) QCoreApplication::removeTranslator(&english);
        }
        QApplication::setPalette(original);
    }
};

int main(int argc, char** argv) {
    // the second program of anotherProcessOfTheProfileIsFollowed(): the parent's private HOME, a new name, gone
    if(argc == 4 && QByteArray(argv[1]) == "--rename-as-another-program") {
        const QString key = QString::fromLocal8Bit(argv[2]), name = QString::fromLocal8Bit(argv[3]);
        int one = 1;
        PCManFM::Application app(one, argv);
        app.settings().load(QStringLiteral("libraries-test"));
        auto state = ExplorerLibraries::instance()->state();
        state.libraries[ExplorerLibraries::idOfKey(key)].name = name;
        ExplorerLibraries::instance()->apply(state);
        ExplorerAsyncSave::waitIdle();
        return 0;
    }
    QTemporaryDir home{QDir::tempPath() + u"/lib-XXXXXX"_s};
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + QStringLiteral("/.local/state")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "system");   // the source language (Portuguese)
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("libraries-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    LibrariesTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_libraries.moc"
