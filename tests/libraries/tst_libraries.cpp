// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Preferences > Libraries (docs/fidelity/libraries.md): the six user folders of the navigation pane can point somewhere else (for this
// program only), be hidden, reordered and given an own icon. Everything is driven through the real page (mouse clicks on its controls, the
// real folder / file chooser with its test script) and checked on real windows: rows of the pane, the folder a click opens, the pixels of
// the icons, the file a drop creates. Private HOME/XDG.
//   LIBRARIES_SHOTS=<dir>  writes the page (light/dark, pt and en), the confirmation box and a window with a custom icon.
#include "application.h"
#include "explorerbounded.h"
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

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/sidepane.h>

#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QDropEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QStyle>
#include <QTabBar>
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
