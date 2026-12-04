// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Details pane (Alt+Shift+P) and the "Details" button (items 10 and 12 of phase 8): content by type/selection, button geometry,
// shortcut, state, width, persistence, theme, DPR and text without clipping. The measurements come from .state/p8/details-ref (VM, physical px).
#include "application.h"
#include "exploreranimation.h"
#include "explorerdetailspane.h"
#include "explorericons.h"
#include "explorercomputerpage.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "../textfit/textfit.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/core/thumbnailjob.h>

#include <QAbstractItemView>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QItemSelectionModel>
#include <QElapsedTimer>
#include <QPainter>
#include <QRunnable>
#include <QSemaphore>
#include <QThreadPool>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QHelpEvent>
#include <QWindow>
#include <QtTest>
#include <QRegularExpression>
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

// Occupies every thread of a pool until released: what is queued behind it cannot start (how the tests make "a job still pending" deterministic).
namespace {
// The Type row may end with the name of the machine's own default application of the type (w49: "Arquivo XYZ (Text Editor)"): these tests are about the label.
QString withoutApplication(QString type) { return type.remove(QRegularExpression(QStringLiteral(" \\([^()]*\\)$"))); }
}

class PoolHold {
public:
    explicit PoolHold(QThreadPool* pool) : pool_(pool), n_(pool->maxThreadCount()) {
        for(int i = 0; i < n_; ++i) {
            auto* r = QRunnable::create([this] { running_.fetchAndAddRelaxed(1); sem_.acquire(); });
            r->setAutoDelete(true);
            pool_->start(r);
        }
        QElapsedTimer timer; timer.start();
        while(running_.loadRelaxed() < n_ && timer.elapsed() < 5000) QTest::qWait(5);
    }
    ~PoolHold() { release(); }
    bool holding() const { return running_.loadRelaxed() >= n_ && !released_; }
    void release() { if(released_) return; released_ = true; sem_.release(n_); pool_->waitForDone(5000); }
private:
    QThreadPool* pool_;
    int n_;
    QSemaphore sem_;
    QAtomicInt running_;
    bool released_ = false;
};

// A fixture source for describeComputerPage (no GIO, no host volumes).
class DriveSource final : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override {}
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString&) override {}
};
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
        // a folder with many pictures (the preview must not depend on the folder's own thumbnail traffic)
        QVERIFY(QDir(dir_.path()).mkdir(QStringLiteral("fotos")));
        for(int i = 0; i < 60; ++i) {
            QImage small(32, 24, QImage::Format_RGB32); small.fill(QColor(200, 60, 40));
            QVERIFY(small.save(path(QStringLiteral("fotos/f%1.png").arg(i, 2, 10, QLatin1Char('0')))));
        }
        QFile svg(path(QStringLiteral("pequeno.svg")));
        QVERIFY(svg.open(QIODevice::WriteOnly));
        svg.write("<svg xmlns='http://www.w3.org/2000/svg' width='30' height='20'><rect width='30' height='20' fill='red'/></svg>");
        svg.close();
        QFile big(path(QStringLiteral("enorme.svg")));
        QVERIFY(big.open(QIODevice::WriteOnly));
        big.write("<svg xmlns='http://www.w3.org/2000/svg' width='300' height='200'><!--");
        big.write(QByteArray(int(kMaxSvgBytesForDimensions) + 4096, 'x'));
        big.write("--><rect width='30' height='20' fill='red'/></svg>");
        big.close();
    }

    // ---- pure helpers ---------------------------------------------------------------------------------------------------
    void formatSizeFollowsTheWindowsPane_data() {
        QTest::addColumn<qulonglong>("bytes");
        QTest::addColumn<QString>("expected");
        QTest::newRow("0") << 0ULL << "0 bytes";
        QTest::newRow("1") << 1ULL << "1 bytes";           // Windows has no singular
        QTest::newRow("394") << 394ULL << "394 bytes";
        QTest::newRow("1000") << 1000ULL << "1000 bytes";         // no digit grouping ("1.000 bytes")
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

    // w33: the pane of an open Recycle Bin shows the empty bin with nothing in it and the full bin with something
    void theLixeiraLocationShowsTheEmptyOrTheFullBin() {
        const QLocale pt(QLocale::Portuguese, QLocale::Brazil);
        const auto pixels = [&](int n) { return describe({}, Fm::FilePath::fromUri("trash:///"), n, pt).icon.pixmap(32, 32).toImage(); };
        const QImage empty = pixels(0), full = pixels(3);
        QVERIFY(!empty.isNull() && !full.isNull());
        QCOMPARE(empty, ExplorerIcons::trashIcon(false).pixmap(32, 32).toImage());
        QCOMPARE(full, ExplorerIcons::trashIcon(true).pixmap(32, 32).toImage());
        QVERIFY2(empty != full, "the empty and the full bin must be different pictures");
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
        QTRY_COMPARE(rowLabels(p->content()), (QStringList{QStringLiteral("Tipo"), QStringLiteral("Tamanho"), QStringLiteral("Local do arquivo"),
                                                           QStringLiteral("Data de modificação"), QStringLiteral("Dimensões")}));   // read off the GUI thread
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
        QCOMPARE(withoutApplication(value(p->content(), QStringLiteral("Tipo"))), QStringLiteral("Arquivo XYZ"));
        selectNames(w.get(), {QStringLiteral("sem_extensao")});
        QTRY_COMPARE(p->content().title, QStringLiteral("sem_extensao"));
        QCOMPARE(withoutApplication(value(p->content(), QStringLiteral("Tipo"))), QStringLiteral("Arquivo"));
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


    // ---- review: B1 (jobs storm, preview), sync I/O, drive rows, rounding, width, margins ---------------------------------------------
    static QColor heroColor(ExplorerDetailsPane* p) {
        const QImage g = p->grab().toImage();
        const qreal dpr = g.devicePixelRatio();
        return g.pixelColor(int((kGripWidth + 149) * dpr), int(110 * dpr));
    }
    static bool heroIs(ExplorerDetailsPane* p, const QColor& c) { const QColor h = heroColor(p); return qAbs(h.red() - c.red()) < 8 && qAbs(h.green() - c.green()) < 8 && qAbs(h.blue() - c.blue()) < 8; }
    void usedPercentRoundsUpLikeTheVm() {
        constexpr qulonglong GiB = 1ULL << 30;
        // the VM drive: 62,8 GB total / 10,3 GB free (both truncated) = 83,44 .. 83,63 % used, shown as 84 %
        QCOMPARE(usedPercent(qulonglong(62.8 * GiB), qulonglong(10.4 * GiB)), 84);     // 83,44 %
        QCOMPARE(usedPercent(qulonglong(62.8 * GiB), qulonglong(10.3 * GiB)), 84);     // 83,60 %
        QCOMPARE(usedPercent(qulonglong(62.9 * GiB), qulonglong(10.3 * GiB)), 84);     // 83,62 %
        QCOMPARE(usedPercent(qulonglong(62.85 * GiB), qulonglong(62.85 * GiB * (1 - 0.8396))), 84);
        QCOMPARE(usedPercent(1000, 1000), 0);
        QCOMPARE(usedPercent(1000, 0), 100);
        QCOMPARE(usedPercent(1000, 999), 1);                                           // a bit used is not 0 %
        QCOMPARE(usedPercent(1000, 5000), 0);                                          // free > total (stale numbers) never goes negative
        QCOMPARE(usedPercent(0, 0), 0);
        QCOMPARE(usedPercent(~0ULL, 0), 100);                                          // no overflow of total * 100
        QCOMPARE(usedPercent(~0ULL, ~0ULL / 2), 51);
    }
    void severalItemsAreDescribedByTheirCountAlone() {
        const Content c = describeMany(5000);
        QVERIFY(c.kind == Content::Kind::Multiple && c.rows.isEmpty() && !c.properties && !c.share);
        QCOMPARE(c.title, QStringLiteral("5000 itens selecionados"));
        QVERIFY(!c.info.isEmpty());
    }
    void aStormOfModelChangesDoesNotRestartThePreview() {
        PoolHold hold(previewPool());   // the first job is still queued while the "folder" keeps changing
        QVERIFY(hold.holding());
        auto w = open(lightPalette(), path(QStringLiteral("fotos")));
        toggle(w.get());
        PANE(w);
        QTRY_VERIFY(view(w.get())->model()->rowCount() >= 60);
        selectNames(w.get(), {QStringLiteral("f10.png")});
        QTRY_COMPARE(p->content().title, QStringLiteral("f10.png"));
        auto* model = view(w.get())->model();
        const int selRow = view(w.get())->selectionModel()->selectedRows().first().row();
        QCOMPARE(p->previewJobsStarted(), quint64(1));
        // 1) before the picture is back (folder still busy): hundreds of changes of the selected row and of the others
        for(int i = 0; i < 300; ++i) {
            const int row = i % model->rowCount();
            Q_EMIT model->dataChanged(model->index(row, 0), model->index(row, model->columnCount() - 1));
        }
        QTest::qWait(60);
        QCOMPARE(p->previewJobsStarted(), quint64(1));          // the same picture: one job, however many refreshes
        QCOMPARE(p->previewJobsCancelled(), quint64(0));
        hold.release();
        QTRY_VERIFY_WITH_TIMEOUT(heroIs(p, QColor(200, 60, 40)), 8000);
        // 2) once painted: changes of OTHER rows do not even refresh the pane; changes of the selected one do not restart anything
        QTest::qWait(500);   // let the folder's own load/thumbnail traffic settle
        const quint64 refreshes = p->refreshCount();
        for(int i = 0; i < 300; ++i) {
            const int row = (selRow + 1 + i % (model->rowCount() - 1)) % model->rowCount();
            Q_EMIT model->dataChanged(model->index(row, 0), model->index(row, model->columnCount() - 1));
        }
        QTest::qWait(60);
        QCOMPARE(p->refreshCount(), refreshes);
        for(int i = 0; i < 300; ++i) Q_EMIT model->dataChanged(model->index(selRow, 0), model->index(selRow, 2));
        QTest::qWait(60);
        QCOMPARE(p->previewJobsStarted(), quint64(1));
        QVERIFY(heroIs(p, QColor(200, 60, 40)));               // and the hero never blinked back to the icon
        // a whole-model change that includes the selected row (a sort, a big load) is one refresh, not one per signal
        const quint64 before = p->refreshCount();
        for(int i = 0; i < 300; ++i) Q_EMIT model->dataChanged(model->index(0, 0), model->index(model->rowCount() - 1, 0));
        QTest::qWait(60);
        QVERIFY2(p->refreshCount() - before <= 2, qPrintable(QString::number(p->refreshCount() - before)));
        QCOMPARE(p->previewJobsStarted(), quint64(1));
    }
    void thePreviewDoesNotWaitForTheFolderThumbnailQueue() {
        PoolHold busy(Fm::ThumbnailJob::threadPool());   // the folder view's thumbnails keep libfm's single thread busy
        QVERIFY(busy.holding());
        auto w = open(lightPalette(), path(QStringLiteral("fotos")));
        toggle(w.get());
        PANE(w);
        selectNames(w.get(), {QStringLiteral("f11.png")});
        QTRY_COMPARE(p->content().title, QStringLiteral("f11.png"));
        QTRY_VERIFY_WITH_TIMEOUT(heroIs(p, QColor(200, 60, 40)), 8000);
    }
    void movingTheSelectionCancelsThePendingPreview() {
        PoolHold hold(previewPool());
        QVERIFY(hold.holding());
        auto w = open(lightPalette(), path(QStringLiteral("fotos")));
        toggle(w.get());
        PANE(w);
        selectNames(w.get(), {QStringLiteral("f12.png")});
        QTRY_COMPARE(p->content().title, QStringLiteral("f12.png"));
        QCOMPARE(p->previewJobsStarted(), quint64(1));
        QCOMPARE(p->previewJobsCancelled(), quint64(0));
        selectNames(w.get(), {QStringLiteral("f13.png")});
        QTRY_COMPARE(p->content().title, QStringLiteral("f13.png"));
        QCOMPARE(p->previewJobsStarted(), quint64(2));
        QCOMPARE(p->previewJobsCancelled(), quint64(1));       // f12's job is told to stop before it ever ran
        view(w.get())->selectionModel()->clearSelection();
        QTRY_VERIFY(p->content().kind == Content::Kind::Location);
        QCOMPARE(p->previewJobsCancelled(), quint64(2));
        selectNames(w.get(), {QStringLiteral("f14.png")});
        QTRY_COMPARE(p->content().title, QStringLiteral("f14.png"));
        toggle(w.get());                                        // hiding the pane stops its job too
        QCOMPARE(p->previewJobsCancelled(), quint64(3));
        hold.release();
        QTest::qWait(100);
        toggle(w.get());                                        // shown again: the picture is asked for again, and arrives
        QTRY_VERIFY_WITH_TIMEOUT(heroIs(p, QColor(200, 60, 40)), 8000);
    }
    void aRewrittenPictureGetsANewPreview() {
        const QString file = path(QStringLiteral("fotos/muda.png"));
        QImage a(32, 24, QImage::Format_RGB32); a.fill(QColor(200, 60, 40));
        QVERIFY(a.save(file));
        auto w = open(lightPalette(), path(QStringLiteral("fotos")));
        toggle(w.get());
        PANE(w);
        selectNames(w.get(), {QStringLiteral("muda.png")});
        QTRY_VERIFY_WITH_TIMEOUT(heroIs(p, QColor(200, 60, 40)), 8000);
        const qint64 oldMtime = p->content().imageMtime;
        QVERIFY(oldMtime != 0);
        QImage b(64, 48, QImage::Format_RGB32); b.fill(QColor(30, 60, 220));
        QVERIFY(b.save(file));
        QFile f(file); QVERIFY(f.open(QIODevice::ReadWrite)); QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(30), QFileDevice::FileModificationTime)); f.close();
        QTRY_VERIFY_WITH_TIMEOUT(p->content().imageMtime != oldMtime, 10000);   // the folder monitor refreshed the file info
        QTRY_VERIFY_WITH_TIMEOUT(heroIs(p, QColor(30, 60, 220)), 10000);        // not the old picture of the same path
        QFile::remove(file);
    }
    void imageDimensionsAreReadOffTheGuiThread() {
        PoolHold hold(dimensionsPool());
        QVERIFY(hold.holding());
        auto w = open(lightPalette());
        toggle(w.get());
        selectNames(w.get(), {QStringLiteral("imagem.png")});
        PANE(w);
        QTRY_COMPARE(p->content().title, QStringLiteral("imagem.png"));
        QTest::qWait(150);
        QVERIFY2(!rowLabels(p->content()).contains(QStringLiteral("Dimensões")), "the header read ran on the GUI thread (or did not wait for its pool)");
        QCOMPARE(p->dimensionJobsStarted(), quint64(1));
        hold.release();
        QTRY_COMPARE(value(p->content(), QStringLiteral("Dimensões")), QStringLiteral("640 x 480"));
        QCOMPARE(p->dimensionJobsStarted(), quint64(1));
        // another refresh of the same picture does not read it again
        p->refresh(); QTest::qWait(60);
        QCOMPARE(p->dimensionJobsStarted(), quint64(1));
        QCOMPARE(value(p->content(), QStringLiteral("Dimensões")), QStringLiteral("640 x 480"));
    }
    void aHugeSvgIsNeverMeasured() {
        QCOMPARE(imageDimensions(path(QStringLiteral("pequeno.svg"))), QSize(30, 20));
        QElapsedTimer timer; timer.start();
        QVERIFY(!imageDimensions(path(QStringLiteral("enorme.svg"))).isValid());
        QVERIFY2(timer.elapsed() < 100, qPrintable(QString::number(timer.elapsed())));
        QVERIFY(QFileInfo(path(QStringLiteral("enorme.svg"))).size() > kMaxSvgBytesForDimensions);
    }
    void theDriveRowsOfAComputerPageTileAreTheWindowsOnes() {
        auto* source = new DriveSource;
        const auto entry = [](const QString& id, const QString& name, ExplorerDriveEntry::Kind kind, qint64 total, qint64 freeBytes, const QString& fs) {
            ExplorerDriveEntry e; e.id = id; e.name = name; e.kind = kind; e.mounted = true; e.total = total; e.free = freeBytes; e.fsType = fs; e.uri = QStringLiteral("file:///tmp/") + id;
            return e;
        };
        constexpr qint64 GiB = qint64(1) << 30;
        ExplorerDriveEntry z = entry(QStringLiteral("z"), QStringLiteral("Data"), ExplorerDriveEntry::Network, -1, -1, QString()); z.connected = false; z.mounted = false;
        source->list << entry(QStringLiteral("c"), QStringLiteral("Windows (C:)"), ExplorerDriveEntry::Fixed, qint64(62.85 * GiB), qint64(62.85 * GiB * (1 - 0.8396)), QStringLiteral("NTFS"))
                     << entry(QStringLiteral("d"), QStringLiteral("Unidade de CD (D:)"), ExplorerDriveEntry::Optical, 836LL << 20, 0, QStringLiteral("CDFS"))
                     << entry(QStringLiteral("e"), QStringLiteral("Vazio"), ExplorerDriveEntry::Fixed, 0, 0, QStringLiteral("TMPFS"))
                     << entry(QStringLiteral("f"), QStringLiteral("Sem dado"), ExplorerDriveEntry::Fixed, 1000, -1, QStringLiteral("EXT4"))
                     << z;
        ExplorerComputerPage page(source);
        source->setParent(&page);
        page.resize(900, 400);
        const QLocale pt(QLocale::Portuguese, QLocale::Brazil);
        const auto describeId = [&](const QString& id) { page.clearSelection(); page.setCurrentId(id, true); return describeComputerPage(page, pt); };
        // Windows (C:): Type / Used space / Free space / Total size / File system (BitLocker has no Linux counterpart)
        Content c = describeId(QStringLiteral("c"));
        QVERIFY(c.kind == Content::Kind::Drive);
        QCOMPARE(c.title, QStringLiteral("Windows (C:)"));
        QCOMPARE(rowLabels(c), (QStringList{QStringLiteral("Tipo"), QStringLiteral("Espaço usado"), QStringLiteral("Espaço livre"), QStringLiteral("Tamanho total"), QStringLiteral("Sistema de arquivos")}));
        QCOMPARE(value(c, QStringLiteral("Tipo")), QStringLiteral("Disco Local"));
        QCOMPARE(value(c, QStringLiteral("Espaço usado")), QStringLiteral("84%"));
        QCOMPARE(value(c, QStringLiteral("Espaço livre")), QStringLiteral("10,0 GB"));
        QCOMPARE(value(c, QStringLiteral("Tamanho total")), QStringLiteral("62,8 GB"));
        QCOMPARE(value(c, QStringLiteral("Sistema de arquivos")), QStringLiteral("NTFS"));
        QVERIFY(c.properties && !c.share);
        // the CD: no "Espaço usado" (VM: Unidade de CD, Free space 0 bytes, Size total 836 MB, CDFS)
        c = describeId(QStringLiteral("d"));
        QCOMPARE(rowLabels(c), (QStringList{QStringLiteral("Tipo"), QStringLiteral("Espaço livre"), QStringLiteral("Tamanho total"), QStringLiteral("Sistema de arquivos")}));
        QCOMPARE(value(c, QStringLiteral("Espaço livre")), QStringLiteral("0 bytes"));
        QCOMPARE(value(c, QStringLiteral("Tamanho total")), QStringLiteral("836 MB"));
        QCOMPARE(value(c, QStringLiteral("Tipo")), QStringLiteral("Unidade de CD"));
        // unknown capacity (total 0 / free -1): no space rows at all, never "0 bytes"
        for(const char* id : {"e", "f"}) {
            c = describeId(QString::fromLatin1(id));
            QCOMPARE(rowLabels(c), (QStringList{QStringLiteral("Tipo"), QStringLiteral("Sistema de arquivos")}));
        }
        // a drive that is not connected: only its type
        c = describeId(QStringLiteral("z"));
        QCOMPARE(rowLabels(c), (QStringList{QStringLiteral("Tipo")}));
        QCOMPARE(value(c, QStringLiteral("Tipo")), QStringLiteral("Unidade de Rede Desconectada"));
        // the same size text as the tiles of the page
        c = describeId(QStringLiteral("c"));
        QCOMPARE(value(c, QStringLiteral("Tamanho total")), explorerComputerSizeText(qint64(62.85 * GiB)));
    }
    void restoredWidthSurvivesTheWindowReachingItsFinalSize() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setDetailsPaneVisible(true);
        settings.setDetailsPaneWidth(700);
        QApplication::setPalette(lightPalette());
        WinPtr w(new MainWindow(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData())));
        w->resize(1920, 1000);
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QTest::qWait(500);
        PANE(w);
        QVERIFY(p->isVisible());
        QCOMPARE(p->width(), 700);                              // was 555: clamped by the window as it was BEFORE its final size
        QCOMPARE(settings.detailsPaneWidth(), 700);             // and the clamped value was written back over the user's
        QCOMPARE(p->desiredPaneWidth(), 700);
        w->resize(800, 600);
        QTRY_VERIFY(p->width() < 700 && p->width() >= kMinWidth);
        QCOMPARE(settings.detailsPaneWidth(), 700);             // a small window squeezes the pane, it does not forget the width
        w->resize(1920, 1000);
        QTRY_COMPARE(p->width(), 700);
        p->setPaneWidth(500);                                   // a deliberate change is the new wish
        QCOMPARE(settings.detailsPaneWidth(), 500);
        QCOMPARE(p->desiredPaneWidth(), 500);
        settings.setDetailsPaneVisible(false);
        settings.setDetailsPaneWidth(302);
    }
    void commandBarMarginsAreRestoredBeforeTheNextLayoutNotOnATimer() {
        auto w = open(lightPalette());
        auto* cmd = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        QVERIFY(cmd);
        auto* b = button(w.get());
        const QPoint at = b->mapTo(cmd, QPoint());
        for(int round = 0; round < 4; ++round) {
            // a StyleChange of the bar itself, then the whole theme switch (palette + app style sheet) as the Options page does
            if(round < 2) cmd->setStyleSheet(round % 2 ? QStringLiteral("QToolBar { }") : QStringLiteral("QToolBar { spacing: 0px; }"));
            else QApplication::setPalette(round % 2 ? darkPalette() : lightPalette());
            QCoreApplication::sendPostedEvents(nullptr, 0);   // posted events only: the 0 ms timer cannot have fired
            QCoreApplication::sendPostedEvents(nullptr, 0);
            qInfo("round %d margins %d,%d,%d,%d", round, cmd->layout()->contentsMargins().left(), cmd->layout()->contentsMargins().top(), cmd->layout()->contentsMargins().right(), cmd->layout()->contentsMargins().bottom());
            QCOMPARE(cmd->layout()->contentsMargins(), QMargins(6, 8, 14, 5));
            QCOMPARE(b->mapTo(cmd, QPoint()), at);
        }
        QApplication::setPalette(lightPalette());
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
