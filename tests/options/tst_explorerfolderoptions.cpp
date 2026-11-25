// SPDX-License-Identifier: GPL-2.0-or-later
#include "application.h"
#include "mainwindow.h"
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
#include "explorericons.h"
#include "explorercleanicon.h"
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
#include <QStyle>
#include <QStyleOptionButton>

using namespace PCManFM;

class FolderOptionsTest : public QObject {
    Q_OBJECT
    static constexpr bool compiledWithClean = EXPECT_CLEAN_ICONS;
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
    // Indicador do widget real (grab de verdade, com o DPR da janela); `rect` em coordenadas lógicas do checkbox.
    static QRect indicatorRect(QCheckBox* box) {
        QStyleOptionButton option;
        option.initFrom(box);
        option.rect = box->rect();
        return box->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, box);
    }
    // Recorte do grab() da JANELA real (o que o usuário vê, com o fundo e o DPR dela), em coordenadas lógicas do widget.
    static QImage grabRect(QWidget* widget, const QRect& logical) {
        QWidget* top = widget->window();
        const QImage image = top->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const qreal dpr = image.devicePixelRatio();
        const QPoint origin = widget->mapTo(top, logical.topLeft());
        return image.copy(QRect(QPoint(qFloor(origin.x() * dpr), qFloor(origin.y() * dpr)), QSize(qRound(logical.width() * dpr), qRound(logical.height() * dpr))));
    }
    // `expected` (a arte pintada sobre o fundo) está em algum ponto de `logical` da janela real, pixel a pixel. A posição física de um
    // widget a DPR fracionário é arredondada pelo Qt; procura-se ±3 px em torno da prevista, em vez de supor o arredondamento.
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
    static QColor surroundOf(QCheckBox* box) {   // fundo real ao lado da caixa, lido da janela já pintada
        return grabRect(box, QRect(-2, box->height() / 2, 1, 1)).pixelColor(0, 0);
    }
    // Troca o conjunto também pela variável (ela vence a preferência); devolve o valor anterior ao restaurar.
    struct SetOverride {
        QByteArray previous;
        bool had = qEnvironmentVariableIsSet("EXPLORER_ICON_SET");
        SetOverride() : previous(qgetenv("EXPLORER_ICON_SET")) {}
        void set(bool clean) { qputenv("EXPLORER_ICON_SET", clean ? "clean" : "fluent"); app()->setCleanIconSet(clean); }
        ~SetOverride() {
            if(had) qputenv("EXPLORER_ICON_SET", previous); else qunsetenv("EXPLORER_ICON_SET");
            app()->setCleanIconSet(true);
        }
    };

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

    void iconSetCheckboxIsComplete_appliesCancelsRestoresAndSwitchesLive() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto restoreSet = qScopeGuard([] { app()->setCleanIconSet(true); });
        app()->setCleanIconSet(true);
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        QCOMPARE(dialog->size(), QSize(380, 487));
        auto* tabs = dialog->findChild<QTabWidget*>();
        QCOMPARE(tabs->currentIndex(), 0);
        QWidget* page = tabs->currentWidget();
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("cleanIconSet"));
        QVERIFY2(box, "Geral must carry the icon set checkbox");
        QCOMPARE(QString(box->text()).replace(QLatin1Char('\n'), QLatin1Char(' ')), QStringLiteral("Usar ícones estilo Windows (redesenhados)"));
        QCOMPARE(box->isEnabled(), compiledWithClean);
        QCOMPARE(box->isChecked(), compiledWithClean);
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        // Nothing may be clipped or overlap on the fixed-height page: every control inside the page, wide enough for its text,
        // and the classic-menu row (two text lines + Restaurar Padrões) is still whole.
        QVERIFY(box->isVisibleTo(page));
        const QRect pageRect = page->rect();
        for(auto* control : page->findChildren<QAbstractButton*>()) {
            if(!control->isVisibleTo(page)) continue;
            const QRect r(control->mapTo(page, QPoint(0, 0)), control->size());
            QVERIFY2(pageRect.contains(r), qPrintable(QStringLiteral("%1 %2 sticks out of the page %3").arg(control->objectName(), QString::number(r.bottom()), QString::number(pageRect.bottom()))));
            QVERIFY2(control->width() >= control->minimumSizeHint().width(),   // no control is narrower than its text
                     qPrintable(QStringLiteral("'%1' is clipped: %2 < %3 wide").arg(control->text()).arg(control->width()).arg(control->minimumSizeHint().width())));
            if(control == box || control->objectName() == QLatin1String("classicContextMenu"))   // the two new/shared rows show every text line
                QVERIFY2(control->height() >= control->fontMetrics().height() * (control->text().count(QLatin1Char('\n')) + 1), qPrintable(QStringLiteral("'%1' height %2").arg(control->text()).arg(control->height())));
        }
        for(auto* label : page->findChildren<QLabel*>()) {   // wrapped text must have the height of all its lines (the Privacidade notes)
            if(!label->isVisibleTo(page) || !label->wordWrap() || label->text().isEmpty()) continue;
            QVERIFY2(label->height() >= label->heightForWidth(label->width()), qPrintable(QStringLiteral("'%1' is cut: %2 < %3").arg(label->text()).arg(label->height()).arg(label->heightForWidth(label->width()))));
        }
        auto* classic = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults"));
        QVERIFY(classic && restore);
        QVERIFY(classic->height() >= classic->sizeHint().height());
        QVERIFY(classic->geometry().right() < restore->geometry().left());
        QVERIFY(restore->geometry().bottom() < page->height());
        const QRect boxRect(box->mapTo(page, QPoint(0, 0)), box->size()), classicRect(classic->mapTo(page, QPoint(0, 0)), classic->size());
        QVERIFY2(!boxRect.intersects(classicRect), "the icon set checkbox overlaps the classic menu row");
        const auto out = qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS");
        if(!out.isEmpty()) QVERIFY(dialog->grab().save(QDir(out).filePath(QStringLiteral("options-general-iconset.png"))));
        if(compiledWithClean) {   // D5: a caixa marcada (#005FB8) e a desmarcada (#626262) são o SVG Clean no indicador real
            QVERIFY(countRgb(grabRect(box, indicatorRect(box)), 0x005FB8) > 0);
            QVERIFY(countRgb(grabRect(classic, indicatorRect(classic)), 0x626262) > 0);
        }

        if(!compiledWithClean) {
            box->click();
            QTest::mouseClick(restore, Qt::LeftButton);
            QVERIFY(!box->isEnabled());
            QVERIFY(!box->isChecked());
            QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
            return;
        }

        box->setChecked(false);                                       // Cancel discards
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(app()->settings().cleanIconSet());
        QVERIFY(ExplorerIcons::cleanSetActive());

        dialog = open(window);
        box = dialog->findChild<QCheckBox*>(QStringLiteral("cleanIconSet"));
        QVERIFY(box->isChecked());
        box->setChecked(false);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);   // Aplicar: live, the dialog stays
        QVERIFY(!app()->settings().cleanIconSet());
        QVERIFY(!ExplorerIcons::cleanSetActive());
        QVERIFY(QIcon::themeName().startsWith(QStringLiteral("win11-fluent")));
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        {   // troca ao vivo: o diálogo aberto volta ao painter Fluent (sem #626262)
            auto* liveClassic = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
            QCOMPARE(countRgb(grabRect(liveClassic, indicatorRect(liveClassic)), 0x626262), 0);
        }
        const QString file = app()->settings().profileDir(QStringLiteral("folder-options-test")) + QStringLiteral("/settings.conf");
        QCOMPARE(QSettings(file, QSettings::IniFormat).value(QStringLiteral("Appearance/IconSet")).toString(), QStringLiteral("fluent"));

        restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults"));
        QTest::mouseClick(restore, Qt::LeftButton);                  // Restaurar Padrões: back to clean, applied only on Aplicar/OK
        QVERIFY(box->isChecked());
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(!app()->settings().cleanIconSet());
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(app()->settings().cleanIconSet());
        QVERIFY(QIcon::themeName().startsWith(QStringLiteral("win11-clean")));
        QCOMPARE(QSettings(file, QSettings::IniFormat).value(QStringLiteral("Appearance/IconSet")).toString(), QStringLiteral("clean"));
    }


    void optionsCheckBoxesUseTheCleanCheckboxArtAndKeepTheFluentPainter() {
        if(!compiledWithClean) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        set.set(true);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        auto* off = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));   // OptionsCheckBox, desmarcada
        auto* on = dialog->findChild<QCheckBox*>(QStringLiteral("cleanIconSet"));          // OptionsCheckBox, marcada
        QVERIFY(off && on && on->isChecked() && !off->isChecked());
        QVERIFY(off->isEnabled() && on->isEnabled());
        const qreal dpr = off->devicePixelRatioF();
        if(qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) QCOMPARE(dpr, qEnvironmentVariable("QT_SCALE_FACTOR").toDouble());   // qreal, não int
        {   // o raster do motor sai na caixa física (13 x DPR, arredondado para cima) com o DPR pedido: não é 1x ampliado
            const QPixmap pm = ExplorerIcons::icon(QStringLiteral("checkbox-checked")).pixmap(QSize(13, 13), dpr);
            QCOMPARE(pm.size(), QSize(qCeil(13 * dpr), qCeil(13 * dpr)));
            QCOMPARE(pm.devicePixelRatio(), dpr);
        }
        const auto art = [&](const char* name, QCheckBox* box, const QColor& surround) {
            const QRect r = indicatorRect(box);
            QImage expected(QSize(r.width() + 1, r.height() + 1) * dpr, QImage::Format_ARGB32_Premultiplied);   // 1 px de fundo (fase subpixel)
            expected.setDevicePixelRatio(dpr);
            expected.fill(surround);
            QPainter painter(&expected);
            painter.translate(subPixelPhase(box, r));
            const QPoint at((r.width() - 13) / 2, (r.height() - 13) / 2);
            ExplorerIcons::icon(QString::fromLatin1(name)).paint(&painter, QRect(at, QSize(13, 13)));
            painter.end();
            return expected;
        };
        const QRect rOff = indicatorRect(off), rOn = indicatorRect(on);
        const QColor surroundOff = surroundOf(off), surroundOn = surroundOf(on);

        // 1) Arte Clean: pixels exatos do SVG, sem resto do indicador do Fusion, e #626262 / #005FB8 no indicador.
        const QImage gotOff = grabRect(off, rOff), gotOn = grabRect(on, rOn);
        QVERIFY2(ExplorerIcons::resourcePath(QStringLiteral("checkbox-unchecked"), false).contains(QStringLiteral("win11-clean")), "precisa da arte Clean");
        QVERIFY2(countRgb(gotOff, 0x626262) >= int(16 * dpr * dpr), qPrintable(QStringLiteral("borda #626262: %1").arg(countRgb(gotOff, 0x626262))));
        QVERIFY2(countRgb(gotOn, 0x005FB8) >= int(100 * dpr * dpr), qPrintable(QStringLiteral("preenchimento #005FB8: %1").arg(countRgb(gotOn, 0x005FB8))));
        QCOMPARE(countRgb(gotOff, 0x6b6b6b), 0);   // a borda do painter antigo
        QCOMPARE(countRgb(gotOn, 0x0067b9), 0);
        QVERIFY2(windowContains(off, rOff, art("checkbox-unchecked", off, surroundOff)), "a arte desmarcada não aparece pixel a pixel na janela real");
        QVERIFY2(windowContains(on, rOn, art("checkbox-checked", on, surroundOn)), "a arte marcada não aparece pixel a pixel na janela real");
        // Contraste no fundo real do painel (sempre claro): relatado e acima de 3:1.
        const double cBorder = contrast(QColor(0x626262), surroundOff), cFill = contrast(QColor(0x005FB8), surroundOn);
        qInfo().noquote() << QStringLiteral("contraste Opções (DPR %5, fundo medido no grab da janela): borda #626262 sobre %1 = %2:1; marcada #005FB8 sobre %3 = %4:1")
                             .arg(surroundOff.name()).arg(cBorder, 0, 'f', 2).arg(surroundOn.name()).arg(cFill, 0, 'f', 2).arg(dpr);
        QVERIFY(cBorder >= 3.0 && cFill >= 3.0);
        const auto out = qEnvironmentVariable("EXPLORER_OPTIONS_ARTIFACTS");
        if(!out.isEmpty()) QVERIFY(dialog->grab().save(QDir(out).filePath(QStringLiteral("options-checkbox-clean.png"))));

        // 2) PartiallyChecked não tem SVG: painter atual nos dois conjuntos (sem a arte Clean).
        off->setTristate(true);
        off->setCheckState(Qt::PartiallyChecked);
        const QImage partialClean = grabRect(off, rOff);
        QCOMPARE(countRgb(partialClean, 0x626262), 0);
        QCOMPARE(countRgb(partialClean, 0x005FB8), 0);
        off->setCheckState(Qt::Unchecked);
        off->setTristate(false);

        // 3) Troca ao vivo para o Fluent: o painter anterior, com o diálogo aberto.
        set.set(false);
        QVERIFY(!ExplorerIcons::cleanSetActive());
        const QImage fluentOff = grabRect(off, rOff), fluentOn = grabRect(on, rOn);
        QCOMPARE(countRgb(fluentOff, 0x626262), 0);
        QCOMPARE(countRgb(fluentOn, 0x005FB8), 0);
        QVERIFY(countRgb(fluentOff, 0x6b6b6b) > 0);
        QVERIFY(countRgb(fluentOn, 0x0067b9) > 0);
        off->setTristate(true);
        off->setCheckState(Qt::PartiallyChecked);
        QCOMPARE(grabRect(off, rOff), partialClean);   // o tri-state é igual nos dois conjuntos
        off->setCheckState(Qt::Unchecked);
        off->setTristate(false);

        // 4) E de volta ao Clean, também ao vivo.
        set.set(true);
        QCOMPARE(grabRect(off, rOff), gotOff);
        QCOMPARE(grabRect(on, rOn), gotOn);

        // 5) Sob o shell escuro o painel continua claro e a arte é a mesma (sem `.dark`): pixels idênticos, mesmo contraste.
        const QPalette savedPalette = QApplication::palette();
        const auto restorePalette = qScopeGuard([&] { QApplication::setPalette(savedPalette); });
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(32, 32, 32)); dark.setColor(QPalette::WindowText, Qt::white);
        dark.setColor(QPalette::Base, QColor(28, 28, 28)); dark.setColor(QPalette::Text, Qt::white);
        QApplication::setPalette(dark);
        dialog->close();
        QTRY_VERIFY(!window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        dialog = open(window);
        QVERIFY(dialog);
        off = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        on = dialog->findChild<QCheckBox*>(QStringLiteral("cleanIconSet"));
        QVERIFY(off && on);
        QCOMPARE(grabRect(off, indicatorRect(off)), gotOff);
        QCOMPARE(grabRect(on, indicatorRect(on)), gotOn);
        QVERIFY(contrast(QColor(0x626262), surroundOf(off)) >= 3.0 && contrast(QColor(0x005FB8), surroundOf(on)) >= 3.0);
    }


    // O motor devolver ícone nulo (SVG claro/escuro ausente) não pode deixar a caixa sem indicador: o painter antigo desenha.
    void optionsCheckBoxKeepsThePainterWhenTheEngineYieldsNoIcon() {
        if(!compiledWithClean) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        set.set(true);
        const auto restore = qScopeGuard([old = ExplorerCleanIcon::resolver()] { ExplorerCleanIcon::resolver() = old; });
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        auto* off = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        auto* on = dialog->findChild<QCheckBox*>(QStringLiteral("cleanIconSet"));
        QVERIFY(off && on && on->isChecked());
        QVERIFY(countRgb(grabRect(off, indicatorRect(off)), 0x626262) > 0);   // com o motor: arte Clean
        ExplorerCleanIcon::resolver() = [](const QString&) { return QIcon(); };
        QVERIFY(ExplorerIcons::cleanSetActive());
        QVERIFY(ExplorerCleanIcon::checkboxArt(off).isNull());
        const QImage plainOff = grabRect(off, indicatorRect(off)), plainOn = grabRect(on, indicatorRect(on));
        QCOMPARE(countRgb(plainOff, 0x626262), 0);
        QCOMPARE(countRgb(plainOn, 0x005FB8), 0);
        QVERIFY2(countRgb(plainOff, 0x6b6b6b) > 0, "sem ícone o painter antigo precisa desenhar a borda (#6b6b6b)");
        QVERIFY2(countRgb(plainOn, 0x0067b9) > 0, "sem ícone o painter antigo precisa preencher a caixa marcada (#0067b9)");
    }

    // Rótulo, mnemônico e foco do caminho Clean do OptionsCheckBox são os mesmos do caminho Fluent (QCheckBox::paintEvent):
    // recorte à direita do indicador, sem e com foco, com e sem '&'.
    void optionsCheckBoxLabelMnemonicAndFocusMatchTheFluentPath() {
        if(!compiledWithClean) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        set.set(true);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        window.show();
        auto* dialog = open(window);
        QVERIFY(dialog);
        dialog->setAttribute(Qt::WA_KeyboardFocusChange);   // Fusion só desenha o retângulo de foco após navegação por teclado
        dialog->activateWindow();
        auto* off = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        QVERIFY(off);
        const QRect indicator = indicatorRect(off);
        const QRect labelArea(indicator.right() + 3, 0, off->width() - indicator.right() - 3, off->height());   // folga: a 1,5x o indicador Fluent (14 lógicos) ocupa 21 px e a arte 20
        QVERIFY(labelArea.width() > 40);
        const QString original = off->text();
        const auto restoreText = qScopeGuard([&] { off->setText(original); });
        struct Shot { QImage plain, focused, mnemonic, mnemonicFocused; };
        const auto shoot = [&](Shot& shot) {
            off->clearFocus();
            shot.plain = grabRect(off, labelArea);
            off->setFocus(Qt::TabFocusReason);
            QTRY_VERIFY(off->hasFocus());
            shot.focused = grabRect(off, labelArea);
            off->setText(QStringLiteral("Usar menus de contexto &clássicos"));
            shot.mnemonicFocused = grabRect(off, labelArea);
            off->clearFocus();
            shot.mnemonic = grabRect(off, labelArea);
            off->setText(original);
        };
        Shot clean, fluent;
        shoot(clean);
        QVERIFY(!QTest::currentTestFailed());
        set.set(false);
        QVERIFY(!ExplorerIcons::cleanSetActive());
        shoot(fluent);
        QVERIFY(!QTest::currentTestFailed());
        QVERIFY2(fluent.focused != fluent.plain, "o foco precisa alterar o recorte do rótulo (senão o teste seria vazio)");
        QVERIFY2(fluent.mnemonic != fluent.plain, "o texto com & precisa alterar o recorte (senão o teste seria vazio)");
        QVERIFY2(clean.plain == fluent.plain, "rótulo sem foco difere do caminho Fluent");
        QVERIFY2(clean.focused == fluent.focused, "foco difere do caminho Fluent");
        QVERIFY2(clean.mnemonic == fluent.mnemonic, "mnemônico difere do caminho Fluent");
        QVERIFY2(clean.mnemonicFocused == fluent.mnemonicFocused, "mnemônico com foco difere do caminho Fluent");
    }

    void iconSetOverride_data() {
        QTest::addColumn<QByteArray>("overrideValue");
        QTest::addColumn<bool>("prefersClean");
        QTest::addColumn<bool>("requestsClean");
        QTest::addColumn<bool>("validOverride");
        QTest::newRow("unset") << QByteArray{} << true << true << false;
        QTest::newRow("clean-over-fluent") << QByteArray("  ClEaN  ") << false << true << true;
        QTest::newRow("fluent-over-clean") << QByteArray("fluent") << true << false << true;
        QTest::newRow("invalid-prefers-clean") << QByteArray("bogus") << true << true << false;
        QTest::newRow("invalid-prefers-fluent") << QByteArray("bogus") << false << false << false;
        QTest::newRow("blank-prefers-clean") << QByteArray("  ") << true << true << false;
    }

    void iconSetOverride() {
        QFETCH(QByteArray, overrideValue);
        QFETCH(bool, prefersClean);
        QFETCH(bool, requestsClean);
        QFETCH(bool, validOverride);
        const auto restoreSet = qScopeGuard([] {
            qunsetenv("EXPLORER_ICON_SET");
            app()->setCleanIconSet(true);
        });
        if(!overrideValue.isNull()) QVERIFY(qputenv("EXPLORER_ICON_SET", overrideValue));
        app()->setCleanIconSet(prefersClean);

        QCOMPARE(ExplorerIcons::cleanSetAvailable(), compiledWithClean);
        QCOMPARE(ExplorerIcons::cleanSetActive(), compiledWithClean && requestsClean);
        const QString prefix = compiledWithClean && requestsClean ? QStringLiteral("win11-clean") : QStringLiteral("win11-fluent");
        QVERIFY(QIcon::themeName().startsWith(prefix));
        const auto folder = QStringLiteral("folder");
        for(const bool dark : {false, true}) {
            const QString cleanDir = dark ? QStringLiteral(":/icons/win11-clean-dark") : QStringLiteral(":/icons/win11-clean");
            QCOMPARE(QDir(cleanDir).exists(), compiledWithClean);
            QCOMPARE(QFile::exists(cleanDir + QStringLiteral("/index.theme")), compiledWithClean);
            QCOMPARE(QFile::exists(cleanDir + QStringLiteral("/scalable/places/folder.svg")), compiledWithClean);
            const QString resource = ExplorerIcons::resourcePath(folder, dark);
            QVERIFY(resource.startsWith(QStringLiteral(":/icons/") + prefix + (dark ? QStringLiteral("-dark/") : QStringLiteral("/"))));
            QVERIFY(QFile::exists(resource));
        }
        QCOMPARE(QFile::exists(QStringLiteral(":/icons/clean-names.json")), compiledWithClean);
        QCOMPARE(QFile::exists(QStringLiteral(":/icons/clean-aliases.json")), compiledWithClean);
        QVERIFY(!QIcon::fromTheme(folder).pixmap(32, 32).isNull());

        QTemporaryDir root;
        QVERIFY(root.isValid());
        MainWindow window(path(root.path()));
        auto* dialog = open(window);
        QVERIFY(dialog);
        const auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("cleanIconSet"));
        QVERIFY(box);
        QCOMPARE(box->isChecked(), compiledWithClean && prefersClean);
        QCOMPARE(box->isEnabled(), compiledWithClean);
        QCOMPARE(box->toolTip().contains(QStringLiteral("EXPLORER_ICON_SET")), compiledWithClean && validOverride);
        if(compiledWithClean) {
            QVERIFY(box->toolTip().contains(QStringLiteral("Desmarcado, usa os ícones Fluent.")));
        } else {
            QCOMPARE(box->toolTip(), QStringLiteral("Esta compilação não inclui os ícones redesenhados."));
            QCOMPARE(box->accessibleDescription(), box->toolTip());
        }
    }

    void secondaryOverrideDoesNotReachPrimary() {
        const auto restoreSet = qScopeGuard([] {
            qunsetenv("EXPLORER_ICON_SET");
            app()->setCleanIconSet(true);
        });
        QVERIFY(qputenv("EXPLORER_ICON_SET", "fluent"));
        app()->setCleanIconSet(true);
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
        childEnv.insert(QStringLiteral("EXPLORER_ICON_SET"), QStringLiteral("clean"));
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
        QVERIFY(!ExplorerIcons::cleanSetActive());
        QVERIFY(app()->settings().cleanIconSet());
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
        QCOMPARE(dialog->size(), QSize(380, 487));
        auto* tabs = dialog->findChild<QTabWidget*>();
        QWidget* page = tabs->currentWidget();
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("centeredStatusInfo"));
        QVERIFY2(box, "Geral must carry the status-bar checkbox");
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
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);   // Aplicar: live, the dialog stays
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

        auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults"));
        QTest::mouseClick(restore, Qt::LeftButton);                   // Restaurar Padrões: off, applied only on Aplicar/OK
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

    // Integration (wave 5 A+B+C on the same fixed 380x487 page): the real Geral page carries, at once, the new "status bar" check box and the
    // "Personalizar…" button of the context-menu editor. Every control keeps its own room (nothing overlaps, nothing is cut), the dialog keeps its
    // measured size, and the button really opens the editor window from this APPLICATION-MODAL dialog: usable at once (input is not blocked) and
    // still there, as an independent window, once the dialog is gone.
    void generalPageKeepsEveryControlWhole_andCustomizeOpensTheMenuEditor() {
        SetOverride set;
        if(compiledWithClean) set.set(true);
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
        QCOMPARE(dialog->size(), QSize(380, 487));                    // the measured size is kept with everything on the page
        auto* tabs = dialog->findChild<QTabWidget*>();
        QWidget* page = tabs->currentWidget();
        auto* custom = dialog->findChild<QPushButton*>(QStringLiteral("customizeContextMenu"));
        auto* statusBox = dialog->findChild<QCheckBox*>(QStringLiteral("centeredStatusInfo"));
        auto* classic = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults"));
        auto* clear = dialog->findChild<QPushButton*>(QStringLiteral("clearAppHistory"));
        QVERIFY(custom && statusBox && classic && restore && clear);
        for(QAbstractButton* b : {static_cast<QAbstractButton*>(custom), static_cast<QAbstractButton*>(statusBox), static_cast<QAbstractButton*>(classic), static_cast<QAbstractButton*>(restore), static_cast<QAbstractButton*>(clear)}) {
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
        if(compiledWithClean) {   // the new check box paints the clean art too (#626262 frame when off, #005FB8 fill when on), at this DPR
            const qreal dpr = statusBox->devicePixelRatioF();
            const QRect r = indicatorRect(statusBox);
            const QImage off = grabRect(statusBox, r);
            QVERIFY2(countRgb(off, 0x626262) >= int(16 * dpr * dpr), qPrintable(QStringLiteral("frame #626262: %1").arg(countRgb(off, 0x626262))));
            QCOMPARE(countRgb(off, 0x6b6b6b), 0);   // the old painter's frame
            statusBox->setChecked(true);
            const QImage on = grabRect(statusBox, r);
            QVERIFY2(countRgb(on, 0x005FB8) >= int(100 * dpr * dpr), qPrintable(QStringLiteral("fill #005FB8: %1").arg(countRgb(on, 0x005FB8))));
            QCOMPARE(countRgb(on, 0x0067b9), 0);
            statusBox->setChecked(false);
            QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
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
        SetOverride set;
        if(compiledWithClean) set.set(true);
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
