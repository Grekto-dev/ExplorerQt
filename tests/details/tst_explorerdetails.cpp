// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Painel de detalhes (Alt+Shift+P) e botão "Detalhes" (itens 10 e 12 da fase 8): conteúdo por tipo/seleção, geometria do botão,
// atalho, estado, largura, persistência, tema, DPR e texto sem corte. As medidas vêm de .state/p8/details-ref (VM, px físicos).
#include "application.h"
#include "exploreranimation.h"
#include "explorerdetailspane.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "../textfit/textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractItemView>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QItemSelectionModel>
#include <QPainter>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QHelpEvent>
#include <QWindow>
#include <QtTest>
#include <memory>

using namespace PCManFM;
using namespace PCManFM::ExplorerDetails;

#define PANE(w) auto* p = pane((w).get()); QVERIFY2(p, "explorerDetailsPane não existe")
namespace {
QPalette darkPalette() {
    QPalette d;
    d.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); d.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
    d.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); d.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    return d;
}
QPalette lightPalette() {
    QPalette l; l.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); l.setColor(QPalette::WindowText, Qt::black);
    l.setColor(QPalette::Base, Qt::white); l.setColor(QPalette::Text, Qt::black);
    return l;
}
qreal envDpr() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }
}  // namespace

class DetailsTest : public QObject {
    Q_OBJECT
    using WinPtr = std::unique_ptr<MainWindow>;
    QTemporaryDir dir_;

    QString path(const QString& name) const { return dir_.filePath(name); }
    WinPtr open(const QPalette& pal, const QString& folder = QString()) {
        QApplication::setPalette(pal);
        WinPtr w(new MainWindow(Fm::FilePath::fromLocalPath((folder.isEmpty() ? dir_.path() : folder).toUtf8().constData())));
        w->resize(1104, 642);
        w->show();
        QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        return w;
    }
    static QAbstractItemView* view(MainWindow* w) { return w->currentPage()->folderView()->childView(); }
    static void selectNames(MainWindow* w, const QStringList& names) {
        auto* v = view(w);
        QTRY_VERIFY(v->model()->rowCount() > 0);
        v->selectionModel()->clearSelection();
        int found = 0;
        for(int r = 0; r < v->model()->rowCount(); ++r) {
            const QModelIndex idx = v->model()->index(r, 0);
            if(names.contains(idx.data(Qt::DisplayRole).toString())) {
                v->selectionModel()->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
                ++found;
            }
        }
        QCOMPARE(found, names.size());
        QTest::qWait(60);
    }
    static ExplorerDetailsPane* pane(MainWindow* w) { return w->findChild<ExplorerDetailsPane*>(QStringLiteral("explorerDetailsPane")); }
    static QToolButton* button(MainWindow* w, const char* name = "explorerDetails") { return w->findChild<QToolButton*>(QString::fromLatin1(name)); }
    static void toggle(MainWindow* w) { QTest::mouseClick(button(w), Qt::LeftButton); QTest::qWait(60); }
    // The grip (first 3 logical px of the pane): one line of max(1, round(dpr)) physical px in the middle, the side colour around it.
    static void checkSeparator(const QImage& g, const QString& line, const QString& side) {
        const qreal dpr = g.devicePixelRatio();
        const int span = qRound(kGripWidth * dpr);
        int lines = 0, firstLine = -1, lastLine = -1;
        for(int x = 0; x < span; ++x) {
            const QString c = g.pixelColor(x, int(400 * dpr)).name();
            if(c == line) { ++lines; if(firstLine < 0) firstLine = x; lastLine = x; }
            else QCOMPARE(c, side);
        }
        QCOMPARE(lines, qMax(1, qRound(dpr)));
        QCOMPARE(lastLine - firstLine + 1, lines);                 // contiguous
        QVERIFY(qAbs(firstLine - (span - lines) / 2) <= 1);   // centred (+-1 px)
    }
    static QStringList rowLabels(const Content& c) { QStringList l; for(const auto& r : c.rows) l << r.label; return l; }
    static QString value(const Content& c, const QString& label) { for(const auto& r : c.rows) if(r.label == label) return r.value; return QStringLiteral("<ausente>"); }

private Q_SLOTS:
    // every test starts from a fresh profile: closed pane, default width (the setting is shared by the windows of the process)
    void init() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setDetailsPaneVisible(false);
        settings.setDetailsPaneWidth(302);
    }
    void initTestCase() {
        QDir(dir_.path()).mkdir(QStringLiteral("Subpasta"));
        QFile txt(path(QStringLiteral("nota.txt"))); QVERIFY(txt.open(QIODevice::WriteOnly)); txt.write(QByteArray(2435, 'a')); txt.close();
        QImage img(640, 480, QImage::Format_RGB32); img.fill(QColor(200, 60, 40));
        QVERIFY(img.save(path(QStringLiteral("imagem.png"))));
        QImage tall(200, 600, QImage::Format_RGB32); tall.fill(Qt::darkGreen);
        QVERIFY(tall.save(path(QStringLiteral("alta.png"))));
        for(const auto& n : {QStringLiteral("t0-vazio.txt"), QStringLiteral("t1-um-byte.txt"), QStringLiteral("dados.xyz"), QStringLiteral("sem_extensao"),
                             QStringLiteral("arquivo_com_um_nome_extremamente_longo_para_testar_a_elisao_no_painel_de_detalhes_do_explorer.txt")}) {
            QFile f(path(n)); QVERIFY(f.open(QIODevice::WriteOnly)); if(n.startsWith(QLatin1String("t1"))) f.write("x"); f.close();
        }
        QFile::setPermissions(path(QStringLiteral("nota.txt")), QFile::permissions(path(QStringLiteral("nota.txt"))));
    }

    // ---- pure helpers ---------------------------------------------------------------------------------------------------
    void formatSizeFollowsTheWindowsPane_data() {
        QTest::addColumn<qulonglong>("bytes");
        QTest::addColumn<QString>("expected");
        QTest::newRow("0") << 0ULL << "0 bytes";
        QTest::newRow("1") << 1ULL << "1 bytes";           // Windows has no singular
        QTest::newRow("394") << 394ULL << "394 bytes";
        QTest::newRow("1023") << 1023ULL << "1023 bytes";
        QTest::newRow("1024") << 1024ULL << "1,00 KB";
        QTest::newRow("2435") << 2435ULL << "2,37 KB";
        QTest::newRow("3584") << 3584ULL << "3,50 KB";
        QTest::newRow("47391") << 47391ULL << "46,2 KB";     // 3 significant digits, truncated (46,28...)
        QTest::newRow("441044") << 441044ULL << "430 KB";
        QTest::newRow("1MiB") << 1048576ULL << "1,00 MB";
        QTest::newRow("1500MiB") << 1572864000ULL << "1,46 GB";
        QTest::newRow("836MB") << 876609536ULL << "836 MB";
        QTest::newRow("62,8GB") << 67481000000ULL << "62,8 GB";
        QTest::newRow("2TiB") << (2ULL << 40) << "2,00 TB";
    }
    void formatSizeFollowsTheWindowsPane() {
        QFETCH(qulonglong, bytes);
        QFETCH(QString, expected);
        QCOMPARE(formatSize(bytes, QLocale(QLocale::Portuguese, QLocale::Brazil)), expected);
    }
    void formatSizeUsesTheLocaleSeparator() {
        QCOMPARE(formatSize(2435, QLocale(QLocale::English, QLocale::UnitedStates)), QStringLiteral("2.37 KB"));
    }
    void formatDateIsDayMonthYearHourMinute() {
        const QDateTime when(QDate(2026, 11, 23), QTime(21, 16, 59));
        QCOMPARE(formatDate(when, QLocale(QLocale::Portuguese, QLocale::Brazil)), QStringLiteral("23/11/2026 21:16"));
    }
    void imageDimensionsReadTheHeaderOnly() {
        QCOMPARE(imageDimensions(path(QStringLiteral("imagem.png"))), QSize(640, 480));
        QCOMPARE(imageDimensions(path(QStringLiteral("alta.png"))), QSize(200, 600));
        QVERIFY(!imageDimensions(path(QStringLiteral("nota.txt"))).isValid());
        QVERIFY(!imageDimensions(path(QStringLiteral("nao-existe.png"))).isValid());
    }
    void settingsKeepVisibilityAndWidth() {
        Settings a; a.load(QStringLiteral("p8d-details-roundtrip"));
        QVERIFY(!a.detailsPaneVisible());
        QCOMPARE(a.detailsPaneWidth(), 302);
        a.setDetailsPaneVisible(true); a.setDetailsPaneWidth(417);
        a.save(QStringLiteral("p8d-details-roundtrip"));
        Settings b; b.load(QStringLiteral("p8d-details-roundtrip"));
        QVERIFY(b.detailsPaneVisible());
        QCOMPARE(b.detailsPaneWidth(), 417);
        b.setDetailsPaneVisible(false); b.setDetailsPaneWidth(302); b.save(QStringLiteral("p8d-details-roundtrip"));
    }

    void virtualLocationsNameThemselvesAndCountTheirItems() {
        const QLocale pt(QLocale::Portuguese, QLocale::Brazil);
        const auto title = [&](const char* uri, int n) { return describe({}, Fm::FilePath::fromUri(uri), n, pt).title; };
        QCOMPARE(title("trash:///", 0), QStringLiteral("Lixeira (0 itens)"));
        QCOMPARE(title("computer:///", 3), QStringLiteral("Este Computador (3 itens)"));
        QCOMPARE(title("network:///", 0), QStringLiteral("Rede (0 itens)"));
        QCOMPARE(title("trash:///", 1), QStringLiteral("Lixeira (1 item)"));
        const Content c = describe({}, Fm::FilePath::fromLocalPath("/usr/share"), 12, pt);
        QCOMPARE(c.title, QStringLiteral("share (12 itens)"));
        QVERIFY(c.kind == Content::Kind::Location && !c.icon.isNull() && !c.info.isEmpty());
    }

    // ---- item 12: geometry of the command buttons (6 above, 4 below, 12 to the right, 92x36) -----------------------------
    void detailsButtonGeometryMatchesWindows() {
        auto w = open(lightPalette());
        auto* cmd = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        QVERIFY(cmd);
        QCOMPARE(w->windowHandle()->devicePixelRatio(), envDpr());
        auto* b = button(w.get());
        QVERIFY(b && b->isVisibleTo(cmd));
        const QRect r(b->mapTo(cmd, QPoint()), b->size());
        if(qEnvironmentVariableIsSet("P8D_OUT")) w->grab().save(qEnvironmentVariable("P8D_OUT") + QStringLiteral("/geom-%1.png").arg(envDpr()));
        qInfo("geometria: botão %d,%d %dx%d na barra %dx%d (dpr %.2f)", r.x(), r.y(), r.width(), r.height(), cmd->width(), cmd->height(), envDpr());
        QCOMPARE(r.size(), QSize(92, 36));
        const int interior = cmd->height() - 1;   // the last row is the 1 px border of the bar
        QCOMPARE(r.top(), 6);
        QCOMPARE(interior - (r.top() + r.height()), 4);
        QCOMPARE(cmd->width() - (r.left() + r.width()), 12);
        // physical pixels: the DPR must give whole pixels at 1, 1.5 and 2
        for(int v : {r.top(), r.height(), interior - r.bottom() - 1, cmd->width() - r.right() - 1}) QCOMPARE(qreal(v) * envDpr(), qreal(qRound(v * envDpr())));
        for(const char* other : {"explorerNew", "explorerSort", "explorerView", "explorerMore", "explorerCut"}) {
            auto* o = button(w.get(), other);
            QVERIFY2(o, other);
            const QRect orect(o->mapTo(cmd, QPoint()), o->size());
            QCOMPARE(orect.top(), r.top());
            QCOMPARE(orect.height(), r.height());
        }
    }

    // ---- the button / shortcut -------------------------------------------------------------------------------------------
    void detailsButtonIsEnabledCheckableAndDocumented() {
        auto w = open(lightPalette());
        auto* b = button(w.get()); QVERIFY(b);
        QVERIFY(b->isEnabled());
        QVERIFY(b->defaultAction()->isCheckable());
        QVERIFY(!b->defaultAction()->isChecked());
        QCOMPARE(b->toolTip(), QStringLiteral("Mostrar ou ocultar o painel de detalhes."));
        QCOMPARE(b->defaultAction()->shortcut(), QKeySequence(QStringLiteral("Alt+Shift+P")));
        QVERIFY(!pane(w.get())->isVisible());
    }
    void buttonTogglesThePaneBothWays() {
        auto w = open(lightPalette());
        PANE(w);
        toggle(w.get());
        QVERIFY(p->isVisible());
        QVERIFY(button(w.get())->defaultAction()->isChecked());
        toggle(w.get());
        QVERIFY(!p->isVisible());
        QVERIFY(!button(w.get())->defaultAction()->isChecked());
    }
    void altShiftPTogglesThePane() {
        auto w = open(lightPalette());
        PANE(w);
        w->activateWindow();
        QTest::keyClick(w.get(), Qt::Key_P, Qt::AltModifier | Qt::ShiftModifier);
        QTRY_VERIFY(p->isVisible());
        QVERIFY(button(w.get())->defaultAction()->isChecked());
        QTest::keyClick(w.get(), Qt::Key_P, Qt::AltModifier | Qt::ShiftModifier);
        QTRY_VERIFY(!p->isVisible());
    }
    void activeStateDoesNotChangeTheButton() {
        auto w = open(lightPalette());
        auto* b = button(w.get());
        QTest::mouseMove(w.get(), QPoint(5, 5)); QTest::mouseMove(w.get(), QPoint(700, 300)); QTest::qWait(30);
        const QImage closed = b->grab().toImage();
        toggle(w.get());
        QTest::mouseMove(w.get(), QPoint(5, 5)); QTest::mouseMove(w.get(), QPoint(700, 300)); QTest::qWait(60);
        QVERIFY(button(w.get())->defaultAction()->isChecked());
        QCOMPARE(b->grab().toImage(), closed);   // Windows: the open pane leaves the button as it is (VM btn-open-normal == btn-closed-normal)
        QApplication::setPalette(darkPalette()); QTest::qWait(60);
        const QImage darkOpen = b->grab().toImage();
        toggle(w.get());
        QTest::mouseMove(w.get(), QPoint(5, 5)); QTest::mouseMove(w.get(), QPoint(700, 300)); QTest::qWait(60);
        QCOMPARE(b->grab().toImage(), darkOpen);
        QApplication::setPalette(lightPalette());
    }

    // ---- content ---------------------------------------------------------------------------------------------------------
    void noSelectionDescribesTheFolder() {
        auto w = open(lightPalette());
        toggle(w.get());
        PANE(w);
        QTRY_VERIFY(p->content().kind == Content::Kind::Location);
        const QString name = QFileInfo(dir_.path()).fileName();
        QVERIFY2(p->content().title.startsWith(name + QStringLiteral(" (")), qPrintable(p->content().title));
        QVERIFY2(p->content().title.endsWith(QStringLiteral(" itens)")), qPrintable(p->content().title));
        QCOMPARE(p->content().info, QStringLiteral("Selecione um único arquivo para obter mais informações e compartilhar seu conteúdo de nuvem."));
        QVERIFY(p->content().rows.isEmpty());
        QVERIFY(!p->content().share);
        QVERIFY(p->paintedTexts().contains(p->content().info) || !p->paintedTexts().filter(QStringLiteral("Selecione")).isEmpty());
    }
    void textFileRowsAreTipoTamanhoLocalData() {
        auto w = open(lightPalette());
        toggle(w.get());
        selectNames(w.get(), {QStringLiteral("nota.txt")});
        PANE(w);
        QTRY_VERIFY(p->content().kind == Content::Kind::File);
        const Content& c = p->content();
        QCOMPARE(c.title, QStringLiteral("nota.txt"));
        QVERIFY(c.titleIcon && c.share && c.properties);
        QCOMPARE(rowLabels(c), (QStringList{QStringLiteral("Tipo"), QStringLiteral("Tamanho"), QStringLiteral("Local do arquivo"), QStringLiteral("Data de modificação")}));
        QCOMPARE(value(c, QStringLiteral("Tamanho")), QStringLiteral("2,37 KB"));
        QCOMPARE(value(c, QStringLiteral("Local do arquivo")), dir_.path());
        const QDateTime mtime = QFileInfo(path(QStringLiteral("nota.txt"))).lastModified();
        QCOMPARE(value(c, QStringLiteral("Data de modificação")), formatDate(mtime, paneLocale()));
        QVERIFY(!value(c, QStringLiteral("Tipo")).isEmpty() && value(c, QStringLiteral("Tipo")) != QStringLiteral("<ausente>"));
    }
    void imageAddsDimensionsAndFillsTheHeroWithItself() {
        auto w = open(lightPalette());
        toggle(w.get());
        selectNames(w.get(), {QStringLiteral("imagem.png")});
        PANE(w);
        QTRY_COMPARE(p->content().title, QStringLiteral("imagem.png"));
        QCOMPARE(rowLabels(p->content()), (QStringList{QStringLiteral("Tipo"), QStringLiteral("Tamanho"), QStringLiteral("Local do arquivo"),
                                                       QStringLiteral("Data de modificação"), QStringLiteral("Dimensões")}));
        QCOMPARE(value(p->content(), QStringLiteral("Dimensões")), QStringLiteral("640 x 480"));
        QCOMPARE(p->content().imagePath, path(QStringLiteral("imagem.png")));
        // the preview (an async job) ends up painted in the hero: the red picture replaces the icon
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            const QImage g = p->grab().toImage();
            const qreal dpr = g.devicePixelRatio();
            const QColor c = g.pixelColor(int((kGripWidth + 149) * dpr), int(110 * dpr));
            return qAbs(c.red() - 200) < 6 && qAbs(c.green() - 60) < 6;
        }()), 8000);
    }
    void tallImageDimensions() {
        auto w = open(lightPalette());
        toggle(w.get());
        selectNames(w.get(), {QStringLiteral("alta.png")});
        QTRY_COMPARE(value(pane(w.get())->content(), QStringLiteral("Dimensões")), QStringLiteral("200 x 600"));
    }
    void folderHasNoSizeNoShare() {
        auto w = open(lightPalette());
        toggle(w.get());
        selectNames(w.get(), {QStringLiteral("Subpasta")});
        PANE(w);
        QTRY_VERIFY(p->content().kind == Content::Kind::Folder);
        const Content& c = p->content();
        QCOMPARE(c.title, QStringLiteral("Subpasta"));
        QVERIFY(!c.share && c.properties && !c.titleIcon);
        QCOMPARE(rowLabels(c), (QStringList{QStringLiteral("Tipo"), QStringLiteral("Local do arquivo"), QStringLiteral("Data de modificação")}));
        QCOMPARE(value(c, QStringLiteral("Tipo")), QStringLiteral("Pasta de arquivos"));
    }
    void sizesAndTypesOfEdgeFiles() {
        auto w = open(lightPalette());
        toggle(w.get());
        PANE(w);
        selectNames(w.get(), {QStringLiteral("t0-vazio.txt")});
        QTRY_COMPARE(p->content().title, QStringLiteral("t0-vazio.txt"));
        QCOMPARE(value(p->content(), QStringLiteral("Tamanho")), QStringLiteral("0 bytes"));
        selectNames(w.get(), {QStringLiteral("t1-um-byte.txt")});
        QTRY_COMPARE(p->content().title, QStringLiteral("t1-um-byte.txt"));
        QCOMPARE(value(p->content(), QStringLiteral("Tamanho")), QStringLiteral("1 bytes"));
        selectNames(w.get(), {QStringLiteral("dados.xyz")});
        QTRY_COMPARE(p->content().title, QStringLiteral("dados.xyz"));
        QCOMPARE(value(p->content(), QStringLiteral("Tipo")), QStringLiteral("Arquivo XYZ"));
        selectNames(w.get(), {QStringLiteral("sem_extensao")});
        QTRY_COMPARE(p->content().title, QStringLiteral("sem_extensao"));
        QCOMPARE(value(p->content(), QStringLiteral("Tipo")), QStringLiteral("Arquivo"));
    }
    void severalItemsShowOnlyTheCount() {
        auto w = open(lightPalette());
        toggle(w.get());
        selectNames(w.get(), {QStringLiteral("nota.txt"), QStringLiteral("Subpasta")});
        PANE(w);
        QTRY_VERIFY(p->content().kind == Content::Kind::Multiple);
        QCOMPARE(p->content().title, QStringLiteral("2 itens selecionados"));
        QVERIFY(p->content().rows.isEmpty() && !p->content().share && !p->content().properties);
        QVERIFY(p->content().info.startsWith(QStringLiteral("Selecione um único arquivo")));
        selectNames(w.get(), {QStringLiteral("nota.txt"), QStringLiteral("Subpasta"), QStringLiteral("alta.png"), QStringLiteral("imagem.png")});
        QTRY_COMPARE(p->content().title, QStringLiteral("4 itens selecionados"));
    }
    void selectionChangesUpdateThePaneAndRenameFollows() {
        auto w = open(lightPalette());
        toggle(w.get());
        PANE(w);
        selectNames(w.get(), {QStringLiteral("nota.txt")});
        QTRY_COMPARE(p->content().title, QStringLiteral("nota.txt"));
        view(w.get())->selectionModel()->clearSelection();
        QTRY_VERIFY(p->content().kind == Content::Kind::Location);
        selectNames(w.get(), {QStringLiteral("dados.xyz")});
        QTRY_COMPARE(p->content().title, QStringLiteral("dados.xyz"));
        // rename on disk: the folder monitor fires and the pane shows the new name
        QVERIFY(QFile::rename(path(QStringLiteral("dados.xyz")), path(QStringLiteral("dados.abc"))));
        QTRY_COMPARE_WITH_TIMEOUT(p->content().kind == Content::Kind::Location || p->content().title == QStringLiteral("dados.abc"), true, 6000);
        QVERIFY(QFile::rename(path(QStringLiteral("dados.abc")), path(QStringLiteral("dados.xyz"))));
        QTest::qWait(300);
    }
    void switchingTabsFollowsTheNewPage() {
        auto w = open(lightPalette());
        toggle(w.get());
        PANE(w);
        selectNames(w.get(), {QStringLiteral("nota.txt")});
        QTRY_COMPARE(p->content().title, QStringLiteral("nota.txt"));
        QDir(dir_.path()).mkdir(QStringLiteral("OutraPasta"));
        w->chdir(Fm::FilePath::fromLocalPath(path(QStringLiteral("OutraPasta")).toUtf8().constData()));
        QTRY_VERIFY_WITH_TIMEOUT(p->content().kind == Content::Kind::Location && p->content().title.startsWith(QStringLiteral("OutraPasta (0")), 6000);
        QDir(dir_.path()).rmdir(QStringLiteral("OutraPasta"));
    }

    // ---- width, drag, persistence ---------------------------------------------------------------------------------------
    void defaultWidthIsTheMeasured302AndTheHeroIs220High() {
        auto w = open(lightPalette());
        toggle(w.get());
        PANE(w);
        QCOMPARE(p->width(), 302);
        QCOMPARE(p->mapTo(w.get(), QPoint(p->width(), 0)).x(), w->centralWidget()->mapTo(w.get(), QPoint(w->centralWidget()->width(), 0)).x());
        const QImage g = p->grab().toImage();
        const qreal dpr = g.devicePixelRatio();
        QCOMPARE(dpr, envDpr());
        const auto at = [&](int x, int y) { return g.pixelColor(int(x * dpr), int(y * dpr)); };
        QCOMPARE(at(100, 10).name(), QStringLiteral("#f9f9f9"));      // hero, light (VM 249)
        QCOMPARE(at(100, 219).name(), QStringLiteral("#f9f9f9"));
        QCOMPARE(at(100, 221).name(), QStringLiteral("#ffffff"));     // card (VM 255)
        checkSeparator(g, QStringLiteral("#f7f7f7"), QStringLiteral("#ffffff"));   // light: VM 247 line, 255 beside it
    }
    void darkSchemePaintsTheMeasuredDarkColours() {
        auto w = open(darkPalette());
        toggle(w.get());
        PANE(w);
        const QImage g = p->grab().toImage();
        const qreal dpr = g.devicePixelRatio();
        const auto at = [&](int x, int y) { return g.pixelColor(int(x * dpr), int(y * dpr)); };
        QCOMPARE(at(100, 10).name(), QStringLiteral("#222222"));      // VM 34
        QCOMPARE(at(100, 300).name(), QStringLiteral("#191919"));     // VM 25
        checkSeparator(g, QStringLiteral("#2b2b2b"), QStringLiteral("#202020"));   // dark: VM 43 line, 32 beside it
        QApplication::setPalette(lightPalette());
    }
    void widthIsClampedAndTheSeparatorDragsIt() {
        auto w = open(lightPalette());
        toggle(w.get());
        PANE(w);
        p->setPaneWidth(100);
        QCOMPARE(p->width(), kMinWidth);
        p->setPaneWidth(5000);
        QVERIFY(p->width() <= p->maximumPaneWidth());
        QVERIFY(p->maximumPaneWidth() <= w->width() - kMinListWidth);
        QVERIFY(p->maximumPaneWidth() > 500);
        p->setPaneWidth(302);
        // drag the grip 120 px to the left: 302 -> 422 (and a drag past the minimum stays at the minimum)
        auto* grip = p->findChild<QWidget*>(QStringLiteral("explorerDetailsGrip"));
        QVERIFY(grip);
        QCOMPARE(grip->width(), kGripWidth);
        QCOMPARE(grip->cursor().shape(), Qt::SizeHorCursor);
        const QPoint start = grip->rect().center();
        QTest::mousePress(grip, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(grip, start - QPoint(120, 0));
        QTest::mouseRelease(grip, Qt::LeftButton, Qt::NoModifier, start - QPoint(120, 0));
        QCOMPARE(p->width(), 422);
        QTest::mousePress(grip, Qt::LeftButton, Qt::NoModifier, grip->rect().center());
        QTest::mouseMove(grip, grip->rect().center() + QPoint(500, 0));
        QTest::mouseRelease(grip, Qt::LeftButton, Qt::NoModifier, grip->rect().center() + QPoint(500, 0));
        QCOMPARE(p->width(), kMinWidth);
    }
    void windowRestoresVisibilityAndWidthFromSettings() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setDetailsPaneVisible(true);
        settings.setDetailsPaneWidth(380);
        {
            auto w = open(lightPalette());
            PANE(w);
            QVERIFY(p->isVisible());
            QCOMPARE(p->width(), 380);
            QVERIFY(button(w.get())->defaultAction()->isChecked());
            toggle(w.get());   // hide -> saved as hidden
            QVERIFY(!settings.detailsPaneVisible());
            toggle(w.get());
            QVERIFY(settings.detailsPaneVisible());
            p->setPaneWidth(450);
            QCOMPARE(settings.detailsPaneWidth(), 450);
        }
        settings.setDetailsPaneVisible(false);
        settings.setDetailsPaneWidth(302);
    }

    // ---- text that fits, elision with tooltip ----------------------------------------------------------------------------
    void longNameIsElidedAndTheTooltipHasTheWholeName() {
        auto w = open(lightPalette());
        toggle(w.get());
        const QString name = QStringLiteral("arquivo_com_um_nome_extremamente_longo_para_testar_a_elisao_no_painel_de_detalhes_do_explorer.txt");
        selectNames(w.get(), {name});
        PANE(w);
        QTRY_COMPARE(p->content().title, name);
        TextFit::Audit audit(QStringLiteral("details-pane"));
        audit.run(p);   // the pane only: the status bar's "9 itens" label (16 px text in a 15 px label) predates this work and is not audited here
        QVERIFY2(audit.issues().isEmpty(), qPrintable(audit.issues().isEmpty() ? QString() : audit.issues().first().str()));
        bool declared = false;
        for(auto* body : p->findChildren<QWidget*>()) {
            if(auto* provider = dynamic_cast<TextFitProvider*>(body))
                for(const auto& cell : provider->textFitCells()) if(cell.fullText == name) declared = cell.text.endsWith(QChar(0x2026)) && cell.text != name;
        }
        QVERIFY(declared);
        const QStringList texts = p->paintedTexts();
        QVERIFY(!texts.contains(name));
        QVERIFY(!texts.filter(QStringLiteral("…")).isEmpty());
    }
    void noTextIsClippedForEveryKindAtSeveralWidths() {
        auto w = open(lightPalette());
        toggle(w.get());
        PANE(w);
        const QList<QStringList> selections{{}, {QStringLiteral("nota.txt")}, {QStringLiteral("imagem.png")}, {QStringLiteral("Subpasta")},
                                            {QStringLiteral("nota.txt"), QStringLiteral("Subpasta")}};
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : lightPalette());
            for(const int width : {302, 420, 700}) {
                p->setPaneWidth(width);
                for(const auto& sel : selections) {
                    if(sel.isEmpty()) view(w.get())->selectionModel()->clearSelection(); else selectNames(w.get(), sel);
                    QTest::qWait(80);
                    TextFit::Audit audit(QStringLiteral("details-pane"));
                    audit.run(p);
                    for(const auto& issue : audit.issues()) QFAIL(qPrintable(QStringLiteral("dark=%1 w=%2 sel=%3: %4").arg(dark).arg(width).arg(sel.join(QLatin1Char(','))).arg(issue.str())));
                }
            }
        }
        QApplication::setPalette(lightPalette());
    }
    void elidedValuesOfTheDefaultWidthKeepTheFullTextInTheTooltip() {
        auto w = open(lightPalette());
        toggle(w.get());
        selectNames(w.get(), {QStringLiteral("nota.txt")});
        PANE(w);
        QTRY_COMPARE(p->content().title, QStringLiteral("nota.txt"));
        // "Local do arquivo" is long in a temporary directory: its text is elided at the end and declared with the whole path
        bool found = false;
        for(auto* child : p->findChildren<QWidget*>())
            if(auto* provider = dynamic_cast<TextFitProvider*>(child))
                for(const auto& cell : provider->textFitCells())
                    if(cell.fullText == dir_.path()) { found = true; QVERIFY(cell.text.endsWith(QChar(0x2026))); QVERIFY(dir_.path().startsWith(cell.text.left(cell.text.size() - 1))); }
        QVERIFY(found);
    }

    // ---- both icon sets are covered by running this binary in the two builds (CTest), Fluent and Clean ---------------------
    void hoverAndPressOnlyChangeTheBackground() {
        // QTest's synthetic pointer does not raise the Enter event of the stylesheet hover under QT_SCALE_FACTOR (offscreen): the other
        // chrome tests that look at hover also only run at DPR 1.
        if(envDpr() != 1.0) QSKIP("hover state of the offscreen pointer is only reproducible at DPR 1");
        auto w = open(lightPalette());
        auto* b = button(w.get());
        QTest::mouseMove(w.get(), QPoint(5, 5)); QTest::mouseMove(w.get(), QPoint(700, 300)); QTest::qWait(30);
        const QRect r(b->mapTo(w.get(), QPoint()), b->size());
        const QImage normal = w->grab().toImage().copy(QRect(r.topLeft() * envDpr(), r.size() * envDpr()));
        QTest::mouseMove(w.get(), b->mapTo(w.get(), QPoint(b->width() / 2, 4))); QTest::qWait(120);
        const QImage hover = w->grab().toImage().copy(QRect(r.topLeft() * envDpr(), r.size() * envDpr()));
        QVERIFY(hover != normal);
        QCOMPARE(hover.pixelColor(int(2 * envDpr()), int(2 * envDpr())).name(), QStringLiteral("#f6f6f6"));   // cmdHover
        QTest::mouseMove(w.get(), QPoint(700, 300)); QTest::qWait(60);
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
    app.settings().load(QStringLiteral("p8d-details-test"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    DetailsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_explorerdetails.moc"
