// SPDX-License-Identifier: GPL-2.0-or-later
#include "application.h"
#include "mainwindow.h"
#include "explorerfolderviews.h"
#include "explorercontent.h"
#include "preferencesdialog.h"
#include "statusbar.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filesearchdialog.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QScopeGuard>
#include <QDialogButtonBox>
#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QPalette>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include "explorerfolderoptions.h"
#include "explorermessagebox.h"
#include "explorerthumbcache.h"
#include <QCryptographicHash>
#include <QTimer>
#include "explorericons.h"

#include "explorercontent.h"
#include "explorermenueditor.h"
#include "explorermenustore.h"
#include <QMessageBox>
#include <unistd.h>
#include <QFileInfo>
#include <QSettings>
#include <cmath>
#include <QtMath>
#include <QPainter>
#include "explorerdialogskin.h"
#include "explorerdialogchrome.h"
#include <QStyle>
#include <QStyleOptionButton>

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


    // ---- Caixas D5: `checkbox-unchecked`/`checkbox-checked` (13x13, iguais nos dois temas) ----
    static double luminance(const QColor& c) {
        const auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
    }
    static double contrast(const QColor& a, const QColor& b) {
        const double la = luminance(a), lb = luminance(b);
        return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
    }
    // Indicator of the real widget (a real grab, with the window's DPR); `rect` in the checkbox's logical coordinates.
    static QRect indicatorRect(QCheckBox* box) {
        QStyleOptionButton option;
        option.initFrom(box);
        option.rect = box->rect();
        return box->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, box);
    }
    // Crop of the real WINDOW's grab() (what the user sees, with its background and DPR), in the widget's logical coordinates.
    static QImage grabRect(QWidget* widget, const QRect& logical) {
        QWidget* top = widget->window();
        const QImage image = top->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const qreal dpr = image.devicePixelRatio();
        const QPoint origin = widget->mapTo(top, logical.topLeft());
        return image.copy(QRect(QPoint(qFloor(origin.x() * dpr), qFloor(origin.y() * dpr)), QSize(qRound(logical.width() * dpr), qRound(logical.height() * dpr))));
    }
    // `expected` (the art painted over the background) is somewhere inside `logical` of the real window, pixel by pixel. The physical position of a
    // widget at a fractional DPR is rounded by Qt; we search ±3 px around the predicted one instead of assuming the rounding.
    static bool windowContains(QWidget* widget, const QRect& logical, const QImage& expected) {
        QWidget* top = widget->window();
        const QImage image = top->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const qreal dpr = image.devicePixelRatio();
        const QPoint origin = widget->mapTo(top, logical.topLeft());
        const QImage want = expected.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for(int dy = -3; dy <= 3; ++dy)
            for(int dx = -3; dx <= 3; ++dx) {
                const QPoint at(qFloor(origin.x() * dpr) + dx, qFloor(origin.y() * dpr) + dy);
                if(at.x() < 0 || at.y() < 0 || at.x() + want.width() > image.width() || at.y() + want.height() > image.height()) continue;
                bool same = true;
                for(int y = 0; same && y < want.height(); ++y)
                    for(int x = 0; x < want.width(); ++x)
                        if(image.pixel(at.x() + x, at.y() + y) != want.pixel(x, y)) { same = false; break; }
                if(same) return true;
            }
        return false;
    }
// A widget at a fractional DPR sits at a fractional physical position (logical x DPR); the art is painted from there, so the expected
// raster must be painted with the same sub-pixel phase (in logical units for a painter whose device has this DPR).
static QPointF subPixelPhase(QWidget* widget, const QRect& logical) {
    QWidget* top = widget->window();
    const qreal dpr = top->devicePixelRatioF();
    const QPoint origin = widget->mapTo(top, logical.topLeft());
    return QPointF((origin.x() * dpr - qFloor(origin.x() * dpr)) / dpr, (origin.y() * dpr - qFloor(origin.y() * dpr)) / dpr);
}
    static int countRgb(const QImage& image, QRgb rgb) {
        int n = 0;
        for(int y = 0; y < image.height(); ++y)
            for(int x = 0; x < image.width(); ++x) n += (image.pixel(x, y) & 0xffffff) == (rgb & 0xffffff);
        return n;
    }
    static QColor surroundOf(QCheckBox* box) {   // real background next to the box, read from the already painted window
        return grabRect(box, QRect(-2, box->height() / 2, 1, 1)).pixelColor(0, 0);
    }
    // ---- w78: "Guardar miniaturas em cache" (Keep a cache of thumbnails) ----
    // Answers the confirmation box of the purge (ExplorerMessageBox "thumbnailCachePurgeBox", opened from apply()) by clicking the button whose text
    // contains `answer`, or by sending Esc when `answer` is "Esc". `seen` counts the boxes met; `focusText` is the text of the button that had the focus.
    struct PurgeBoxDriver {
        QTimer timer;
        QPointer<ExplorerMessageBox> current;
        QString answer;
        int seen = 0;
        QString focusText;
        PurgeBoxDriver(const QString& what) : answer(what) {
            timer.setInterval(15);
            QObject::connect(&timer, &QTimer::timeout, &timer, [this] {
                auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
                if(!box || box->objectName() != QStringLiteral("thumbnailCachePurgeBox") || box == current.data()) return;
                current = box;
                ++seen;
                if(auto* focused = qobject_cast<QAbstractButton*>(box->focusWidget())) focusText = focused->text();
                if(answer == QLatin1String("Esc")) {
                    QTest::keyClick(box, Qt::Key_Escape);
                    return;
                }
                for(auto* b : box->findChildren<QAbstractButton*>()) {
                    if(b->isVisible() && b->text().contains(answer)) { b->click(); return; }
                }
                box->reject();
            });
            timer.start();
        }
    };

    static QString cacheRoot() { return ExplorerThumbCache::defaultRoot(); }
    static QString hexFile(int i) { return QString::fromLatin1(QCryptographicHash::hash(QByteArray::number(i), QCryptographicHash::Md5).toHex()) + QStringLiteral(".png"); }
    static void plantFile(const QString& path) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write("png");
    }
    // 3 thumbnails in each of the four size folders + 3 failure markers of ours, and the things around that are NOT ours
    static void plantCache() {
        QDir(cacheRoot()).removeRecursively();
        for(const char* d : {"normal", "large", "x-large", "xx-large", "fail/explorerqt"})
            for(int i = 0; i < 3; ++i) plantFile(cacheRoot() + QLatin1Char('/') + QLatin1String(d) + QLatin1Char('/') + hexFile(i));
        plantFile(cacheRoot() + QStringLiteral("/fail/gnome-thumbnail-factory/") + hexFile(1));
        plantFile(cacheRoot() + QStringLiteral("/readme.txt"));
        plantFile(cacheRoot() + QStringLiteral("/normal/not-a-thumbnail.png"));
    }
    static int ourFiles() {
        int n = 0;
        for(const char* d : {"normal", "large", "x-large", "xx-large", "fail/explorerqt"})
            n += QDir(cacheRoot() + QLatin1Char('/') + QLatin1String(d)).entryList({QStringLiteral("????????????????????????????????.png")}, QDir::Files).size();
        return n;
    }
    static bool othersIntact() {
        return QFileInfo::exists(cacheRoot() + QStringLiteral("/fail/gnome-thumbnail-factory/") + hexFile(1)) && QFileInfo::exists(cacheRoot() + QStringLiteral("/readme.txt"))
            && QFileInfo::exists(cacheRoot() + QStringLiteral("/normal/not-a-thumbnail.png"));
    }
    static QVariant diskKey(const QString& key) {
        const QString file = app()->settings().profileDir(QStringLiteral("folder-options-test")) + QStringLiteral("/settings.conf");
        return QSettings(file, QSettings::IniFormat).value(key);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(!qEnvironmentVariableIsSet("EXPLORER_ICON_SET"));
        QVERIFY(QDBusConnection::sessionBus().isConnected());
        QVERIFY(app()->isPrimary());
    }

    void init() {
        QFile::remove(app()->settings().profileDir(QStringLiteral("folder-options-test")) + QStringLiteral("/settings.conf"));
        app()->settings().load(QStringLiteral("folder-options-test"));
    }

    // Windows' property-sheet buttons (OK, Cancel, Apply) and the page buttons (Customize..., Restore Defaults, Clear, Remove downloaded
    // icons) are text only; the dialog keeps their measured size and the OK default.
    void everyButtonOfTheDialogIsTextOnly_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void everyButtonOfTheDialogIsTextOnly() {
        QFETCH(bool, dark);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QPalette p;
        p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
        QApplication::setPalette(p);
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        int buttons = 0;
        for(auto* tab = dialog->findChild<QTabWidget*>(); tab && true;) {
            for(int i = 0; i < tab->count(); ++i) {
                tab->setCurrentIndex(i);
                for(auto* b : tab->widget(i)->findChildren<QAbstractButton*>()) if(qobject_cast<QPushButton*>(b)) { ++buttons; QVERIFY2(b->icon().isNull(), qPrintable(b->text() + QStringLiteral(" has an icon"))); }
            }
            break;
        }
        QVERIFY(buttons >= 3);
        auto* box = dialog->findChild<QDialogButtonBox*>();
        QVERIFY(box);
        QCOMPARE(box->buttons().size(), 3);
        for(auto* b : box->buttons()) { QVERIFY2(b->icon().isNull(), qPrintable(b->text() + QStringLiteral(" has an icon"))); QVERIFY2(b->width() >= 73 && b->height() >= 21, qPrintable(b->text() + QStringLiteral(" is smaller than the 73x21 button of the property sheet: ") + QString::number(b->width()) + QLatin1Char('x') + QString::number(b->height()))); }   // measured on this very window (75x23 is the message boxes')
        QCOMPARE(box->button(QDialogButtonBox::Ok)->text(), QStringLiteral("OK"));
        QCOMPARE(box->button(QDialogButtonBox::Cancel)->text(), QStringLiteral("Cancelar"));
        QCOMPARE(box->button(QDialogButtonBox::Apply)->text(), QStringLiteral("Aplicar"));
        QVERIFY(qobject_cast<QPushButton*>(box->button(QDialogButtonBox::Ok))->isDefault());
        QVERIFY(!box->button(QDialogButtonBox::Apply)->isEnabled());       // nothing changed yet
        delete dialog;
    }
    // The measured property sheet, 382 x 488 (docs/fidelity/folder-options-look.md; tst_folderoptionslook has the details); the rows that are on their way
    // to Preferences make it taller while they are here. Never taller than a small screen.
    static void verifySheetSize(QDialog* dialog) {
        auto* chrome = ExplorerDialogSkin::chromeOf(dialog);
        QVERIFY2(chrome, "Opções de Pasta is dressed like every dialog (rounded frame, X in the theme)");
        const QSize size = chrome->visibleSize();
        const bool moving = dialog->findChild<QWidget*>(QStringLiteral("folderOptionsMovedRows"));
        QVERIFY2(size == QSize(382, 488) || (moving && size.width() <= 400 && size.height() > 488 && size.height() <= 600), qPrintable(QStringLiteral("visible size %1x%2").arg(size.width()).arg(size.height())));
    }
    void separateModalFollowsTheAppWithThreeTabs_data() { QTest::addColumn<bool>("dark"); QTest::newRow("dark") << true; QTest::newRow("light") << false; }
    void separateModalFollowsTheAppWithThreeTabs() {
        QFETCH(bool, dark);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto restore = qScopeGuard([palette = QApplication::palette()] { QApplication::setPalette(palette); });
        QPalette scheme;
        scheme.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(0xf3, 0xf3, 0xf3));
        scheme.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
        scheme.setColor(QPalette::Base, dark ? QColor(28, 28, 28) : Qt::white);
        scheme.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
        QApplication::setPalette(scheme);
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY2(dialog, "Folder Options must be distinct from the legacy Preferences window");
        QCOMPARE(dialog->parentWidget(), &window);
        QVERIFY(dialog->isModal());
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        verifySheetSize(dialog);
        QCOMPARE(ExplorerDialogSkin::darkOf(dialog), dark);
        const QImage frame = dialog->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal ratio = dialog->grab().devicePixelRatio();
        // the pane and the window are dark (or light) on the pixels, with the app's text colour on top of them
        const QColor corner = QColor::fromRgba(frame.pixel(0, 0));
        QVERIFY2(corner.alpha() < 255, "square corners");
        QVERIFY2(QColor::fromRgba(frame.pixel(frame.width() - 1, frame.height() - 1)).alpha() < 255, "square corners");
        const QColor window_ = QColor::fromRgba(frame.pixel(int(8 * ratio), int(frame.height() / 2)));
        QVERIFY2(dark ? luminance(window_) < 0.12 : luminance(window_) > 0.5, qPrintable(window_.name()));
        auto* tabs = dialog->findChild<QTabWidget*>();
        QVERIFY(tabs);
        QCOMPARE(tabs->count(), 3);   // Windows' three; the way to Preferences is a link on the first one
        QCOMPARE(tabs->tabText(0), QStringLiteral("Geral"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("Modo de Exibição"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("Pesquisar"));
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        showExplorerFolderOptions(&window);
        QCOMPARE(window.findChildren<QDialog*>(QStringLiteral("explorerFolderOptions")).size(), 1);
        const auto out = qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS");
        if(!out.isEmpty()) {
            for(int i = 0; i < 3; ++i) {
                tabs->setCurrentIndex(i);
                QCoreApplication::processEvents();
                QVERIFY(dialog->grab().save(QDir(out).filePath(QStringLiteral("options-%1-%2.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(i))));
            }
        }
        tabs->setCurrentIndex(0);
        tabs->tabBar()->setFocus();
        QTest::keyClick(tabs->tabBar(), Qt::Key_Right);
        QCOMPARE(tabs->currentIndex(), 1);
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")) == nullptr);
    }

    // w19: "Abrir Preferências…" opens THE Preferences window, stacked modal over Folder Options; two clicks never make two windows, Esc closes only the top
    // one, and the pending choices of Folder Options (and its OK / Cancel / Apply) are untouched.
    void preferencesLinkOpensPreferencesOnceStackedOverTheOptions() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* dialog = open(window);
        QVERIFY(dialog);
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        auto* tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(0);
        auto* openPrefs = dialog->findChild<QPushButton*>(QStringLiteral("openPreferences"));
        QVERIFY2(openPrefs, "the General page carries the link");
        QCOMPARE(openPrefs->text(), QStringLiteral("Abrir Preferências…"));
        QVERIFY(openPrefs->isVisibleTo(tabs->currentWidget()));
        QVERIFY(openPrefs->width() >= openPrefs->sizeHint().width());
        // a pending choice on the General tab survives the whole round trip
        tabs->setCurrentIndex(0);
        dialog->findChild<QRadioButton*>(QStringLiteral("openOwnWindow"))->setChecked(true);
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        const auto preferencesWindows = [] {
            QList<PreferencesDialog*> found;
            for(QWidget* w : QApplication::topLevelWidgets()) if(auto* p = qobject_cast<PreferencesDialog*>(w); p && p->isVisible()) found << p;
            return found;
        };
        QVERIFY(preferencesWindows().isEmpty());
        QTest::mouseClick(openPrefs, Qt::LeftButton);
        QTRY_COMPARE(preferencesWindows().size(), 1);
        QPointer<PreferencesDialog> prefs = preferencesWindows().first();
        QVERIFY(QTest::qWaitForWindowExposed(prefs));
        QCOMPARE(prefs->parentWidget(), dialog);                 // stacked over the Folder Options window
        QVERIFY(prefs->isModal());
        QCOMPARE(QApplication::activeModalWidget(), prefs.data());
        openPrefs->click();                                       // a second click (programmatic: the modal blocks the mouse) raises, never duplicates
        openPrefs->click();
        QCOMPARE(preferencesWindows().size(), 1);
        QCOMPARE(window.findChildren<PreferencesDialog*>().size(), 1);   // one object, not just one visible window
        // Esc closes only Preferences; Folder Options is still there with its pending choice
        QTest::keyClick(prefs, Qt::Key_Escape);
        QTRY_VERIFY(!prefs);
        QVERIFY(dialog->isVisible());
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(dialog->findChild<QRadioButton*>(QStringLiteral("openOwnWindow"))->isChecked());
        // it opens again afterwards (a fresh window: the previous one deleted itself)
        QTest::mouseClick(openPrefs, Qt::LeftButton);
        QTRY_COMPARE(preferencesWindows().size(), 1);
        preferencesWindows().first()->close();
        QTRY_COMPARE(preferencesWindows().size(), 0);
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")) == nullptr);
        QVERIFY(!app()->settings().openActivatedFoldersInNewWindow());   // Cancel-like close: nothing was applied
    }

    // w20 (D1): Preferences already open WITHOUT an owner (from the menu) and then asked for through Folder Options (application-modal): it must become
    // that window's modal child and answer to the mouse and the keyboard -- it used to stay visible and inert behind the modal.
    void preferencesOpenedFromTheMenuStaysUsableFromTheOptions() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QPointer<QWidget> prefs = openPreferences();                   // from the menu: no owner, not modal
        QVERIFY(prefs);
        QVERIFY(QTest::qWaitForWindowExposed(prefs));
        QVERIFY(!prefs->isModal());
        auto* dialog = open(window);
        QVERIFY(dialog);
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        auto* tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(0);
        auto* openPrefs = dialog->findChild<QPushButton*>(QStringLiteral("openPreferences"));
        QVERIFY(openPrefs);
        QTest::mouseClick(openPrefs, Qt::LeftButton);
        QTRY_COMPARE(prefs->parentWidget(), dialog);                   // the same window, now stacked over Folder Options
        QVERIFY(prefs->isModal());
        QVERIFY(prefs->isVisible());
        QTRY_COMPARE(QApplication::activeModalWidget(), prefs.data());
        // it answers to the mouse ...
        auto* box = prefs->findChild<QCheckBox*>(QStringLiteral("singleClick"));
        QVERIFY(box);
        const bool before = box->isChecked();
        const QPoint at(box->width() > 8 ? 6 : 1, box->height() / 2);
        QTest::mouseClick(box, Qt::LeftButton, {}, at);
        QTRY_COMPARE(box->isChecked(), !before);
        // ... and to the keyboard: Esc closes it, Folder Options is still there
        QTest::keyClick(prefs, Qt::Key_Escape);
        QTRY_VERIFY(!prefs);
        QVERIFY(dialog->isVisible());
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")) == nullptr);
    }

    // w20 (H6): "Abrir novas abas em: Início | Esta pasta" in Geral (and in Preferences): default Home; applied with Apply; Restore Defaults goes back.
    void newTabChoiceIsInGeneralAndInPreferences() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto& settings = app()->settings();
        settings.setNewTabOpensHome(true);
        MainWindow window(path(root.path()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* dialog = open(window);
        QVERIFY(dialog);
        auto* combo = dialog->findChild<QComboBox*>(QStringLiteral("newTabOpensHome"));
        QVERIFY2(combo, "Opções de Pasta > Geral has the choice");
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->itemText(0), QStringLiteral("Início"));
        QCOMPARE(combo->itemText(1), QStringLiteral("Esta pasta"));
        QCOMPARE(combo->currentIndex(), 0);
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        combo->setCurrentIndex(1);
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(settings.newTabOpensHome());                            // nothing is applied before Apply
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
        QVERIFY(!settings.newTabOpensHome());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        auto* prefs = openPreferences();                                // Preferences shows the same value
        QVERIFY(prefs);
        auto* prefsCombo = prefs->findChild<QComboBox*>(QStringLiteral("newTabOpensHome"));
        QVERIFY2(prefsCombo, "Preferências has the choice too");
        QCOMPARE(prefsCombo->currentIndex(), 1);
        prefs->close();
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults")), Qt::LeftButton);
        QCOMPARE(combo->currentIndex(), 0);
        QTest::keyClick(dialog, Qt::Key_Escape);
        settings.setNewTabOpensHome(true);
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










    void secondaryOverrideDoesNotReachPrimary() {
        const auto restoreSet = qScopeGuard([] {
            qunsetenv("EXPLORER_ICON_SET");
            app()->setWindowsIconTheme(false);
        });
        QVERIFY(qputenv("EXPLORER_ICON_SET", "fluent"));
        app()->setWindowsIconTheme(false);
        const QString primaryTheme = QIcon::themeName();
        QVERIFY(primaryTheme.startsWith(QStringLiteral("win11-fluent")));

        const auto visiblePreferences = []() -> PreferencesDialog* {
            for(auto* widget : QApplication::topLevelWidgets()) {
                auto* preferences = qobject_cast<PreferencesDialog*>(widget);
                if(preferences && preferences->isVisible()) return preferences;
            }
            return nullptr;
        };
        QVERIFY(!visiblePreferences());
        const auto closePreferences = qScopeGuard([&] { delete visiblePreferences(); });
        QProcess secondary;
        auto childEnv = QProcessEnvironment::systemEnvironment();
        childEnv.insert(QStringLiteral("EXPLORER_ICON_SET"), QStringLiteral("windows"));
        secondary.setProcessEnvironment(childEnv);
        secondary.start(QStringLiteral(OPTIONS_APP_BINARY), {QStringLiteral("--show-pref"), QStringLiteral("behavior")});
        const auto stopSecondary = qScopeGuard([&] {
            if(secondary.state() != QProcess::NotRunning) {
                secondary.kill();
                secondary.waitForFinished(3000);
            }
        });
        QVERIFY2(secondary.waitForStarted(3000), qPrintable(secondary.errorString()));
        // Let the primary dispatch D-Bus while the real secondary forwards its request and exits.
        QTRY_COMPARE_WITH_TIMEOUT(secondary.state(), QProcess::NotRunning, 5000);
        const QByteArray stderrOutput = secondary.readAllStandardError();
        QCOMPARE(secondary.exitStatus(), QProcess::NormalExit);
        QVERIFY2(secondary.exitCode() == 0, stderrOutput.constData());
        QTRY_VERIFY(visiblePreferences());
        QCOMPARE(qgetenv("EXPLORER_ICON_SET"), QByteArray("fluent"));
        QCOMPARE(QIcon::themeName(), primaryTheme);
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!app()->settings().windowsIconTheme());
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
        // p12: the box searches the sub-folders too (docs/fidelity/search.md): the nested file is found, the window stays in the folder
        QTest::keyClicks(filter, QStringLiteral("recursion-probe"));
        QTRY_COMPARE(window.currentPage()->folderView()->model()->rowCount(), 1);
        QCOMPARE(window.currentPage()->folderView()->model()->index(0, 0).data().toString(), QStringLiteral("recursion-probe.txt"));
        QCOMPARE(window.currentPage()->path(), path(root.path()));
        // no window is active here (offscreen, two windows), so the Esc shortcut never fires: the box's clear button empties it instead (the local filter
        // of the old box kept folders visible, so the Esc that was here never had to work); Esc itself is covered by tests/search (tst_searchui)
        filter->clear();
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

    // Wave 22: "Lembrar as configurações de exibição de cada pasta" (default on) and "Redefinir Pastas" forgetting the remembered folders
    void rememberFolderViewsOptionAndRedefinirPastas() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        auto* page = window.currentPage();
        QVERIFY(explorerApplyViewMode(page, "xl"));
        const QString key = QString::fromUtf8(page->path().toString().get());
        QVERIFY(ExplorerFolderViews::instance()->lookup(key).has_value());
        QCOMPARE(app()->settings().explorerViewModeDefault(), QByteArray("xl"));

        auto* dialog = open(window);
        QVERIFY(dialog);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        auto* remember = dialog->findChild<QCheckBox*>(QStringLiteral("rememberFolderViews"));
        QVERIFY(remember);
        QVERIFY2(remember->isChecked(), "Windows default: remembering is on");
        QCOMPARE(remember->text(), QStringLiteral("Lembrar as configurações de exibição de cada pasta"));
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("resetFolderView")), Qt::LeftButton);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY2(!ExplorerFolderViews::instance()->lookup(key).has_value(), "Redefinir Pastas must forget the remembered folder");
        QVERIFY(app()->settings().explorerViewModeDefault().isEmpty());

        dialog = open(window);
        QVERIFY(dialog);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        remember = dialog->findChild<QCheckBox*>(QStringLiteral("rememberFolderViews"));
        remember->setChecked(false);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(!app()->settings().rememberFolderViews());
        QVERIFY(explorerApplyViewMode(page, "l"));
        QVERIFY2(!ExplorerFolderViews::instance()->lookup(key).has_value(), "remembering is off: nothing per folder");
        app()->settings().setRememberFolderViews(true);
    }

    static QWidget* openPreferences() {
        app()->preferences(QString());
        for(auto* top : QApplication::topLevelWidgets()) {
            if(top->inherits("PCManFM::PreferencesDialog") && top->isVisible()) return top;
        }
        return nullptr;
    }

    void preferencesOpenBeforeOptionsDoesNotRevertThem() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        window.currentPage()->setLegacyViewMode(Fm::FolderView::CompactMode);
        auto* prefs = openPreferences();
        QVERIFY(prefs);
        QVERIFY(!prefs->findChild<QCheckBox*>(QStringLiteral("singleClick"))->isChecked());
        QVERIFY(prefs->findChild<QCheckBox*>(QStringLiteral("showThumbnails"))->isChecked());

        auto* dialog = open(window);
        QVERIFY(dialog);
        dialog->findChild<QRadioButton*>(QStringLiteral("openSingleClick"))->setChecked(true);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        dialog->findChild<QCheckBox*>(QStringLiteral("alwaysIcons"))->setChecked(true);
        dialog->findChild<QPushButton*>(QStringLiteral("applyFolderView"))->click();
        button(dialog, QDialogButtonBox::Ok)->click();
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(app()->settings().singleClick() && !app()->settings().showThumbnails());
        QCOMPARE(app()->settings().viewMode(), Fm::FolderView::CompactMode);

        // The still-open, non-modal Preferences must show the new values instead of its stale snapshot.
        QVERIFY(prefs->findChild<QCheckBox*>(QStringLiteral("singleClick"))->isChecked());
        QVERIFY(!prefs->findChild<QCheckBox*>(QStringLiteral("showThumbnails"))->isChecked());
        static_cast<QDialog*>(prefs)->accept();
        QVERIFY(app()->settings().singleClick());
        QVERIFY(!app()->settings().showThumbnails());
        QCOMPARE(app()->settings().viewMode(), Fm::FolderView::CompactMode);
        app()->settings().load(QStringLiteral("folder-options-test"));
        QVERIFY(app()->settings().singleClick() && !app()->settings().showThumbnails());
        QCOMPARE(app()->settings().viewMode(), Fm::FolderView::CompactMode);
    }

    void failedSaveReportsErrorAndStaysUnsaved() {
        if(::geteuid() == 0) QSKIP("permissions are not enforced for root");
        const QString profile = QStringLiteral("folder-options-ro");
        QFile::remove(app()->settings().profileDir(profile) + QStringLiteral("/settings.conf"));
        auto& settings = app()->settings();
        settings.load(profile);
        QVERIFY(settings.save(profile));
        const QString dir = settings.profileDir(profile);
        const QString file = dir + QStringLiteral("/settings.conf");
        QVERIFY(QFileInfo::exists(file));
        const auto makeWritable = [&] {
            QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner);
        };
        const auto restore = qScopeGuard(makeWritable);
        QVERIFY(QFile::setPermissions(file, QFile::ReadOwner));
        QVERIFY(QFile::setPermissions(dir, QFile::ReadOwner | QFile::ExeOwner));

        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        dialog->findChild<QRadioButton*>(QStringLiteral("openSingleClick"))->setChecked(true);
        auto* apply = button(dialog, QDialogButtonBox::Apply);
        QVERIFY(apply->isEnabled());
        const auto errorBox = [&] { return dialog->findChild<QMessageBox*>(QStringLiteral("folderOptionsSaveError")); };
        apply->click();
        QTRY_VERIFY(errorBox() && errorBox()->isVisible());
        QVERIFY(!errorBox()->text().isEmpty());
        errorBox()->close();
        QVERIFY2(apply->isEnabled(), "a failed save must not be marked as saved");
        button(dialog, QDialogButtonBox::Ok)->click();
        QVERIFY2(dialog->isVisible(), "OK must not close the window when saving failed");
        QTRY_VERIFY(errorBox() && errorBox()->isVisible());
        errorBox()->close();

        makeWritable();
        apply->click();
        QVERIFY(!apply->isEnabled());
        QSettings saved(file, QSettings::IniFormat);
        bool found = false;
        for(const auto& key : saved.allKeys()) if(key.endsWith(QStringLiteral("SingleClick"))) found = saved.value(key).toBool();
        QVERIFY(found);
        dialog->reject();
        QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")) == nullptr);
        settings.load(QStringLiteral("folder-options-test"));
    }

    void applyToFoldersKeepsExplorerViewChoiceAndRefreshesBackgroundTabs() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("visible")));
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral(".secret")));
        MainWindow window(path(root.path()));
        window.show();
        auto* background = window.currentPage();
        QTRY_VERIFY(childIndex(background, QStringLiteral("visible")).isValid());
        QVERIFY(explorerApplyViewMode(background, "xl"));
        window.addTab(path(root.path()));
        auto* legacy = window.currentPage();
        QVERIFY(legacy != background);
        QTRY_VERIFY(childIndex(legacy, QStringLiteral("visible")).isValid());
        legacy->setLegacyViewMode(Fm::FolderView::CompactMode);
        window.addTab(path(root.path()));
        auto* current = window.currentPage();
        QVERIFY(current != legacy && current != background);
        QTRY_VERIFY(childIndex(current, QStringLiteral("visible")).isValid());
        QVERIFY(explorerApplyViewMode(current, "xl"));
        QVERIFY(background->statusText() == legacy->statusText());
        const auto before = background->statusText();

        auto* dialog = open(window);
        QVERIFY(dialog);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        dialog->findChild<QRadioButton*>(QStringLiteral("showHiddenFolders"))->setChecked(true);
        dialog->findChild<QPushButton*>(QStringLiteral("applyFolderView"))->click();
        button(dialog, QDialogButtonBox::Ok)->click();
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));

        QCOMPARE(app()->settings().viewMode(), Fm::FolderView::ThumbnailMode);
        QVERIFY2(current->explorerViewModeId() && QByteArray(current->explorerViewModeId()) == "xl",
                 "Aplicar às Pastas must keep the current tab's Extra grandes choice");
        QVERIFY2(background->explorerViewModeId() && QByteArray(background->explorerViewModeId()) == "xl",
                 "...and the background tab's choice of the same libfm mode");
        QCOMPARE(legacy->viewMode(), Fm::FolderView::ThumbnailMode);
        QVERIFY(!legacy->explorerViewModeId());
        for(auto* page : {background, legacy, current}) QVERIFY(page->showHidden());
        QVERIFY2(background->statusText() != before, "background tab status text is stale after showing hidden items");
        QCOMPARE(background->statusText(), current->statusText());
        QCOMPARE(legacy->statusText(), current->statusText());
    }

    // Wave 5, item B: "Mostrar o número de itens e o espaço livre na barra de status" (off by default, persisted, live in every window).
    void centeredStatusInfoCheckboxIsOffByDefault_appliesCancelsRestoresAndPersists() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto& settings = app()->settings();
        settings.setCenteredStatusInfo(false);
        MainWindow window(path(root.path()));
        window.show();
        QVERIFY(!window.findChild<StatusBar*>()->centeredInfo());
        auto* dialog = open(window);
        QVERIFY(dialog);
        verifySheetSize(dialog);
        auto* tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(1);   // 0.2.4: the status-bar checkbox lives on \"Modo de Exibição\", no longer on Geral
        QWidget* page = tabs->currentWidget();
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("centeredStatusInfo"));
        QVERIFY2(box, "Modo de Exibição must carry the status-bar checkbox");
        QCOMPARE(box->text(), QStringLiteral("Mostrar número de itens e espaço livre na barra de status"));
        QVERIFY(box->isEnabled());
        QVERIFY(!box->isChecked());                                   // default: off
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(box->toolTip().contains(QStringLiteral("centralizado")));
        // it fits: inside the page, as wide as its text, not overlapping its neighbours, and every line of its text visible
        QVERIFY(box->isVisibleTo(page));
        const QRect pageRect = page->rect();
        const QRect boxRect(box->mapTo(page, QPoint(0, 0)), box->size());
        QVERIFY2(pageRect.contains(boxRect), qPrintable(QStringLiteral("sticks out of the page: %1 %2").arg(boxRect.right()).arg(boxRect.bottom())));
        QVERIFY2(box->width() >= box->sizeHint().width(), qPrintable(QStringLiteral("clipped: %1 < %2").arg(box->width()).arg(box->sizeHint().width())));
        QVERIFY2(box->height() >= box->sizeHint().height(), qPrintable(QStringLiteral("cut: %1 < %2").arg(box->height()).arg(box->sizeHint().height())));
        for(auto* other : page->findChildren<QAbstractButton*>()) {
            if(other == box || !other->isVisibleTo(page)) continue;
            QVERIFY2(!boxRect.intersects(QRect(other->mapTo(page, QPoint(0, 0)), other->size())), qPrintable(other->objectName() + QStringLiteral(" overlaps the status checkbox")));
        }
        if(!qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS").isEmpty()) QVERIFY(dialog->grab().save(QDir(qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS")).filePath(QStringLiteral("options-general-statusinfo.png"))));

        box->setChecked(true);                                        // Cancel discards
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(!settings.centeredStatusInfo());
        QVERIFY(!window.findChild<StatusBar*>()->centeredInfo());

        dialog = open(window);
        box = dialog->findChild<QCheckBox*>(QStringLiteral("centeredStatusInfo"));
        QVERIFY(!box->isChecked());
        box->setChecked(true);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);   // Apply: live, the dialog stays
        QVERIFY(settings.centeredStatusInfo());
        QVERIFY(window.findChild<StatusBar*>()->centeredInfo());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        const QString file = settings.profileDir(QStringLiteral("folder-options-test")) + QStringLiteral("/settings.conf");
        QVERIFY(QSettings(file, QSettings::IniFormat).value(QStringLiteral("Behavior/CenteredStatusInfo")).toBool());   // persisted
        settings.load(QStringLiteral("folder-options-test"));                                                             // ...and read back
        QVERIFY(settings.centeredStatusInfo());
        // a second window opened afterwards starts with it on
        MainWindow second(path(root.path()));
        QVERIFY(second.findChild<StatusBar*>()->centeredInfo());

        auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreViewDefaults"));
        QTest::mouseClick(restore, Qt::LeftButton);                   // Restore Defaults: off, applied only on Apply/OK
        QVERIFY(!box->isChecked());
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(settings.centeredStatusInfo());
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(!settings.centeredStatusInfo());
        QVERIFY(!window.findChild<StatusBar*>()->centeredInfo());
        QVERIFY(!second.findChild<StatusBar*>()->centeredInfo());     // every window follows
        QVERIFY(!QSettings(file, QSettings::IniFormat).value(QStringLiteral("Behavior/CenteredStatusInfo")).toBool());
    }

    void thumbnailCacheCheckboxIsTickedByDefaultSitsBelowAlwaysIconsAndRestoreReticksIt() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto& settings = app()->settings();
        QVERIFY(settings.thumbnailCacheEnabled());
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        auto* tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(1);
        QWidget* page = tabs->currentWidget();
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("thumbnailCache"));
        auto* always = dialog->findChild<QCheckBox*>(QStringLiteral("alwaysIcons"));
        auto* remember = dialog->findChild<QCheckBox*>(QStringLiteral("rememberFolderViews"));
        QVERIFY2(box, "the View tab must carry the thumbnail cache checkbox");
        QVERIFY(always && remember);
        QVERIFY(box->isVisibleTo(page));
        QCOMPARE(box->text(), QStringLiteral("Guardar miniaturas em cache"));
        QVERIFY(box->isEnabled() && box->isChecked());
        QVERIFY(box->toolTip().contains(QStringLiteral("~/.cache/thumbnails")));
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        const int yBox = box->mapTo(dialog, QPoint(0, 0)).y(), yAlways = always->mapTo(dialog, QPoint(0, 0)).y(), yRemember = remember->mapTo(dialog, QPoint(0, 0)).y();
        QVERIFY2(yAlways < yBox && yBox < yRemember, "the row goes right below \"Sempre mostrar ícones, nunca miniaturas\"");
        QVERIFY(box->width() >= box->sizeHint().width() && box->height() >= box->sizeHint().height());
        box->setChecked(false);
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("restoreViewDefaults")), Qt::LeftButton);
        QVERIFY2(box->isChecked(), "Restore Defaults re-ticks the box");
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());   // it equals what is saved: nothing pending
        if(!qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS").isEmpty()) QVERIFY(dialog->grab().save(QDir(qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS")).filePath(QStringLiteral("options-view-thumbcache.png"))));
        dialog->reject();
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
    }

    void untickingAsksThenApplyDeletesOnlyOurCacheAndTheKeyIsSaved() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto& settings = app()->settings();
        MainWindow window(path(root.path()));
        window.show();
        plantCache();
        QCOMPARE(ourFiles(), 15);

        // Apply / OK without changing the box: no question, nothing deleted
        auto* dialog = open(window);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        dialog->findChild<QCheckBox*>(QStringLiteral("alwaysIcons"))->setChecked(true);
        {
            PurgeBoxDriver driver(QStringLiteral("Apagar"));
            QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
            QTest::qWait(150);
            QCOMPARE(driver.seen, 0);
        }
        QCOMPARE(ourFiles(), 15);
        dialog->findChild<QCheckBox*>(QStringLiteral("alwaysIcons"))->setChecked(false);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);

        // unticked + Apply, answer Cancelar: the box is ticked again, nothing is applied (the other pending choice stays pending), nothing deleted
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("thumbnailCache"));
        box->setChecked(false);
        dialog->findChild<QRadioButton*>(QStringLiteral("openSingleClick"))->setChecked(true);
        {
            PurgeBoxDriver driver(QStringLiteral("Cancelar"));
            QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
            QCOMPARE(driver.seen, 1);
            QCOMPARE(driver.focusText, QStringLiteral("Cancelar"));   // the safe button holds the focus when the box opens
        }
        QVERIFY(box->isChecked());
        QVERIFY(dialog->isVisible());
        QVERIFY(settings.thumbnailCacheEnabled());
        QVERIFY(!settings.singleClick());                            // the whole Apply was abandoned
        QVERIFY(dialog->findChild<QRadioButton*>(QStringLiteral("openSingleClick"))->isChecked());
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());   // ... and still pending
        QVERIFY(diskKey(QStringLiteral("Thumbnail/CacheEnabled")).toString() != QStringLiteral("false"));
        QCOMPARE(ourFiles(), 15);

        // Esc on the box = Cancelar too
        box->setChecked(false);
        {
            PurgeBoxDriver driver(QStringLiteral("Esc"));
            QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
            QCOMPARE(driver.seen, 1);
        }
        QVERIFY(box->isChecked());
        QVERIFY(settings.thumbnailCacheEnabled());
        QCOMPARE(ourFiles(), 15);

        // OK, answer "Apagar miniaturas": the key is saved false, the switch is live, the cache is gone, the rest stays
        box->setChecked(false);
        {
            PurgeBoxDriver driver(QStringLiteral("Apagar"));
            QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
            QCOMPARE(driver.seen, 1);
        }
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(!settings.thumbnailCacheEnabled());
        QVERIFY(!Fm::ThumbnailJob::diskCacheEnabled());
        QVERIFY(settings.singleClick());
        QCOMPARE(diskKey(QStringLiteral("Thumbnail/CacheEnabled")).toString(), QStringLiteral("false"));
        QTRY_COMPARE_WITH_TIMEOUT(ourFiles(), 0, 8000);
        QVERIFY(othersIntact());
        for(const char* d : {"normal", "large", "x-large", "xx-large", "fail"}) QVERIFY(QFileInfo(cacheRoot() + QLatin1Char('/') + QLatin1String(d)).isDir());

        // read back by a new process: still off
        settings.load(QStringLiteral("folder-options-test"));
        QVERIFY(!settings.thumbnailCacheEnabled());

        // re-ticking: no question, nothing deleted, nothing restored; the key goes back to true
        plantCache();
        dialog = open(window);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        box = dialog->findChild<QCheckBox*>(QStringLiteral("thumbnailCache"));
        QVERIFY(!box->isChecked());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        box->setChecked(true);
        {
            PurgeBoxDriver driver(QStringLiteral("Apagar"));
            QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
            QTest::qWait(200);
            QCOMPARE(driver.seen, 0);
        }
        QVERIFY(settings.thumbnailCacheEnabled() && Fm::ThumbnailJob::diskCacheEnabled());
        QVERIFY(diskKey(QStringLiteral("Thumbnail/CacheEnabled")).toString() != QStringLiteral("false"));
        QCOMPARE(ourFiles(), 15);
        dialog->reject();
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));

        // Restore Defaults while it is off: ticks it again and Apply turns it on without a question
        settings.setThumbnailCacheEnabled(false);
        QVERIFY(settings.save(QStringLiteral("folder-options-test")));
        dialog = open(window);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        QVERIFY(!dialog->findChild<QCheckBox*>(QStringLiteral("thumbnailCache"))->isChecked());
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("restoreViewDefaults")), Qt::LeftButton);
        QVERIFY(dialog->findChild<QCheckBox*>(QStringLiteral("thumbnailCache"))->isChecked());
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(settings.thumbnailCacheEnabled());
        QCOMPARE(ourFiles(), 15);
    }

    void aFailedSaveDeletesNothingAndTheRetryDoes() {
        if(::geteuid() == 0) QSKIP("permissions are not enforced for root");
        const QString profile = QStringLiteral("folder-options-test");
        auto& settings = app()->settings();
        QVERIFY(settings.save(profile));
        const QString dir = settings.profileDir(profile);
        const QString file = dir + QStringLiteral("/settings.conf");
        QVERIFY(QFileInfo::exists(file));
        const auto makeWritable = [&] {
            QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner);
        };
        const auto restore = qScopeGuard(makeWritable);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        plantCache();
        auto* dialog = open(window);
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("thumbnailCache"));
        QVERIFY(QFile::setPermissions(file, QFile::ReadOwner));
        QVERIFY(QFile::setPermissions(dir, QFile::ReadOwner | QFile::ExeOwner));
        box->setChecked(false);
        const auto errorBox = [&] { return dialog->findChild<QMessageBox*>(QStringLiteral("folderOptionsSaveError")); };
        {
            PurgeBoxDriver driver(QStringLiteral("Apagar"));
            QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
            QCOMPARE(driver.seen, 1);
            QTRY_VERIFY(errorBox() && errorBox()->isVisible());
            errorBox()->close();
            QTest::qWait(400);
            QCOMPARE(ourFiles(), 15);                                      // the choice never reached the disk: nothing is deleted
            QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());  // still pending
            makeWritable();
            QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);
            QVERIFY(driver.seen <= 2);                                      // (the answer to the first question may be asked again)
        }
        QTRY_COMPARE_WITH_TIMEOUT(ourFiles(), 0, 8000);
        QVERIFY(othersIntact());
        QCOMPARE(diskKey(QStringLiteral("Thumbnail/CacheEnabled")).toString(), QStringLiteral("false"));
        dialog->reject();
        QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")) == nullptr);
    }

    // Integration (wave 5 A+B+C on the same fixed 380x487 page): the real Geral page carries, at once, the new "status bar" check box and the
    // "Personalizar…" button of the context-menu editor. Every control keeps its own room (nothing overlaps, nothing is cut), the dialog keeps its
    // measured size, and the button really opens the editor window from this APPLICATION-MODAL dialog: usable at once (input is not blocked) and
    // still there, as an independent window, once the dialog is gone.
    void generalPageKeepsEveryControlWhole_andCustomizeOpensTheMenuEditor() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        ExplorerMenuStore::setFilePathOverride(root.filePath(QStringLiteral("ctx/context-menu.json")));
        const auto resetStore = qScopeGuard([] { ExplorerMenuStore::setFilePathOverride(QString()); });
        MainWindow window(path(root.path()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* dialog = open(window);
        QVERIFY(dialog);
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        verifySheetSize(dialog);
        auto* tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(1);   // 0.2.4: the status-bar, icon-theme and classic-menu rows moved from Geral to \"Modo de Exibição\"
        QWidget* page = tabs->currentWidget();
        auto* custom = dialog->findChild<QPushButton*>(QStringLiteral("customizeContextMenu"));
        auto* statusBox = dialog->findChild<QCheckBox*>(QStringLiteral("centeredStatusInfo"));
        auto* classic = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreViewDefaults"));
        auto* removeIcons = dialog->findChild<QPushButton*>(QStringLiteral("removeDownloadedIcons"));
        QVERIFY(custom && statusBox && classic && restore && removeIcons);
        for(QAbstractButton* b : {static_cast<QAbstractButton*>(custom), static_cast<QAbstractButton*>(statusBox), static_cast<QAbstractButton*>(classic), static_cast<QAbstractButton*>(restore), static_cast<QAbstractButton*>(removeIcons)}) {
            QVERIFY2(b->isVisibleTo(page), qPrintable(b->objectName()));
            QVERIFY2(page->rect().contains(QRect(b->mapTo(page, QPoint(0, 0)), b->size())), qPrintable(b->objectName() + QStringLiteral(" sticks out of the page")));
            QVERIFY2(b->width() >= b->sizeHint().width() && b->height() >= b->sizeHint().height(), qPrintable(b->objectName() + QStringLiteral(" is smaller than its own size hint")));
        }
        QCOMPARE(custom->text(), QStringLiteral("Personalizar…"));
        QVERIFY(custom->isEnabled());
        // no two controls of the page overlap (the page is full: the checkbox, the button and the groups share it)
        const QList<QAbstractButton*> all = page->findChildren<QAbstractButton*>();
        for(int i = 0; i < all.size(); ++i) {
            if(!all[i]->isVisibleTo(page)) continue;
            const QRect a(all[i]->mapTo(page, QPoint(0, 0)), all[i]->size());
            for(int j = i + 1; j < all.size(); ++j) {
                if(!all[j]->isVisibleTo(page)) continue;
                const QRect b(all[j]->mapTo(page, QPoint(0, 0)), all[j]->size());
                QVERIFY2(!a.intersects(b), qPrintable(all[i]->objectName() + QStringLiteral(" (") + all[i]->text() + QStringLiteral(") overlaps ") + all[j]->objectName() + QStringLiteral(" (") + all[j]->text() + QLatin1Char(')')));
            }
        }
        // the layout itself fits the page (nothing is squeezed below its minimum)
        QVERIFY2(page->layout()->minimumSize().height() <= page->height(), qPrintable(QStringLiteral("page minimum %1 > page %2").arg(page->layout()->minimumSize().height()).arg(page->height())));
        // every check box keeps ALL the lines of its caption
        for(auto* box : page->findChildren<QCheckBox*>()) {
            if(!box->isVisibleTo(page) || box->text().isEmpty()) continue;
            QVERIFY2(box->height() >= box->sizeHint().height(), qPrintable(box->text() + QStringLiteral(": cut ") + QString::number(box->height()) + QLatin1Char('<') + QString::number(box->sizeHint().height())));
        }
        // a real click (the window system path, at the indicator and on the text) toggles it: nothing sits on top of it
        for(const QPoint at : {QPoint(8, statusBox->height() / 2), QPoint(statusBox->width() / 2, statusBox->height() / 2)}) {
            QWidget* hit = page->childAt(statusBox->mapTo(page, at));
            QVERIFY2(hit == statusBox, qPrintable(QStringLiteral("at %1,%2 the widget on top is %3 \"%4\"").arg(at.x()).arg(at.y()).arg(QString::fromLatin1(hit ? hit->metaObject()->className() : "null"), hit ? hit->objectName() : QString())));
            QTest::mouseClick(statusBox, Qt::LeftButton, {}, at);
            QVERIFY2(statusBox->isChecked(), "a click on the status-bar check box did not toggle it");
            QTest::mouseClick(statusBox, Qt::LeftButton, {}, at);
            QVERIFY(!statusBox->isChecked());
        }
        if(!qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS").isEmpty()) QVERIFY(dialog->grab().save(QDir(qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS")).filePath(QStringLiteral("options-general-everything.png"))));

        // the button opens the editor as a TRANSIENT window of the modal dialog, and it is usable right away
        const auto findEditor = [&]() -> QDialog* {
            for(QWidget* w : QApplication::topLevelWidgets())
                if(w->objectName() == QLatin1String("explorerMenuEditor") && w->isVisible()) return qobject_cast<QDialog*>(w);
            return nullptr;
        };
        QVERIFY(!findEditor());
        QTest::mouseClick(custom, Qt::LeftButton);
        QDialog* editor = findEditor();
        QVERIFY2(editor, "Personalizar… did not open the editor");
        QPointer<QDialog> guard(editor);
        QVERIFY(QTest::qWaitForWindowExposed(editor));
        QVERIFY(!editor->parentWidget());                                   // not a child: a child crashed the application when Options was dismissed
        QCOMPARE(editor->windowHandle()->transientParent(), dialog->windowHandle());
        QCOMPARE(editor->windowModality(), Qt::NonModal);
        auto* surfaces = editor->findChild<QTabBar*>(QStringLiteral("menuEditorSurfaces"));
        QVERIFY(surfaces);
        QCOMPARE(surfaces->currentIndex(), 0);
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(1).center());   // real input, delivered through the window system path
        QTRY_COMPARE(surfaces->currentIndex(), 1);                                        // ...so the modal dialog does not block it
        // the Options style sheet does not leak onto the editor (its buttons keep the editor's own look)
        QVERIFY2(!editor->styleSheet().isEmpty(), "the editor styles itself");
        // a second click on "Personalizar…" raises the same window instead of opening another
        QTest::mouseClick(custom, Qt::LeftButton);
        int editors = 0;
        for(QWidget* w : QApplication::topLevelWidgets()) editors += w->objectName() == QLatin1String("explorerMenuEditor") && w->isVisible();
        QCOMPARE(editors, 1);
        // dismissing Options (which deletes it) leaves the editor open, alive and usable as an independent window
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QCoreApplication::processEvents();
        QVERIFY(guard);
        QVERIFY(guard->isVisible());
        QVERIFY(guard->windowFlags() & Qt::FramelessWindowHint);
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(0).center());
        QTRY_COMPARE(surfaces->currentIndex(), 0);
        QTest::qWait(50);                                                                 // events queued by the deletion are delivered: no dangling style
        guard->close();
        QTRY_VERIFY(!guard);
    }

    // Security review (10): the editor stays open after Options is dismissed; Options is reopened (application-modal again) and «Personalizar…» is
    // clicked again. The existing, parentless editor is raised - and must take real input although the modal dialog is up.
    void reopeningOptionsAndClickingCustomizeAgainLeavesTheOpenEditorUsable() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        ExplorerMenuStore::setFilePathOverride(root.filePath(QStringLiteral("ctx/context-menu.json")));
        const auto resetStore = qScopeGuard([] { ExplorerMenuStore::setFilePathOverride(QString()); });
        MainWindow window(path(root.path()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto findEditor = [&]() -> QDialog* {
            for(QWidget* w : QApplication::topLevelWidgets())
                if(w->objectName() == QLatin1String("explorerMenuEditor") && w->isVisible()) return qobject_cast<QDialog*>(w);
            return nullptr;
        };
        // 1st time: Options -> Personalizar... -> dismiss Options: the editor lives on, independent
        auto* dialog = open(window);
        QVERIFY(dialog && QTest::qWaitForWindowExposed(dialog));
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("customizeContextMenu")), Qt::LeftButton);
        QDialog* editor = findEditor();
        QVERIFY(editor);
        QPointer<QDialog> guard(editor);
        QVERIFY(QTest::qWaitForWindowExposed(editor));
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QTest::qWait(100);
        QVERIFY(guard && guard->isVisible());
        QVERIFY2(!guard->windowHandle()->transientParent(), "the editor must be independent once Options is gone");
        // 2nd time: the editor is still open when Options is opened again and «Personalizar…» is clicked again
        dialog = open(window);
        QVERIFY(dialog && QTest::qWaitForWindowExposed(dialog));
        QTest::mouseClick(dialog->findChild<QPushButton*>(QStringLiteral("customizeContextMenu")), Qt::LeftButton);
        QCOMPARE(findEditor(), editor);                                     // the same window, raised (not a second one)
        QCOMPARE(guard->windowHandle()->transientParent(), dialog->windowHandle());
        auto* surfaces = guard->findChild<QTabBar*>(QStringLiteral("menuEditorSurfaces"));
        QVERIFY(surfaces);
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(1).center());
        QTRY_COMPARE(surfaces->currentIndex(), 1);                         // a real click is delivered: the modal dialog does not block it
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QTest::qWait(100);
        QVERIFY(guard && guard->isVisible());
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(0).center());
        QTRY_COMPARE(surfaces->currentIndex(), 0);
        guard->close();
        QTRY_VERIFY(!guard);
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
    // Always own the bus, even for a direct invocation. No service activation or host-session access.
    QFile busConfig(isolated.filePath(QStringLiteral("bus.conf")));
    const QByteArray config = QByteArray("<busconfig><type>session</type><listen>unix:abstract=win11-options-")
        + QUuid::createUuid().toByteArray(QUuid::WithoutBraces)
        + "</listen><auth>EXTERNAL</auth><policy context='default'><allow send_destination='*'/>"
          "<allow receive_sender='*'/><allow own='*'/></policy></busconfig>";
    if(!busConfig.open(QIODevice::WriteOnly) || busConfig.write(config) != config.size() || !busConfig.flush()) return 2;
    busConfig.close();
    QProcess bus;
    bus.start(QStringLiteral(OPTIONS_DBUS_DAEMON), {QStringLiteral("--nofork"), QStringLiteral("--print-address=1"),
                                                  QStringLiteral("--config-file=") + busConfig.fileName()});
    const auto stopBus = qScopeGuard([&] {
        if(bus.state() != QProcess::NotRunning) {
            bus.terminate();
            if(!bus.waitForFinished(3000)) {
                bus.kill();
                bus.waitForFinished(3000);
            }
        }
    });
    if(!bus.waitForStarted(3000) || (!bus.canReadLine() && !bus.waitForReadyRead(3000)) || !bus.canReadLine()) {
        qCritical() << "Failed to start private D-Bus:" << bus.errorString() << bus.readAllStandardError();
        return 2;
    }
    if(!qputenv("DBUS_SESSION_BUS_ADDRESS", bus.readLine().trimmed())) return 2;
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qunsetenv("EXPLORER_ICON_SET");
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
