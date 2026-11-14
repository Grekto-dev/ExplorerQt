// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 / content front: file-list look checked against the measured Windows 11 light reference
// (.state/fidelity/reference/phase5/light-*). Pixel checks run on the real offscreen window.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QTreeView>
#include <QHeaderView>
#include <QScrollBar>
#include <QLabel>
#include <QTranslator>
#include <QPainter>
#include <QStyleOptionViewItem>

using namespace PCManFM;

namespace {
QString hex(const QColor& c) { return c.name(QColor::HexRgb); }

QPixmap grabSettled(QWidget* w) {
    QCoreApplication::processEvents();
    QTest::qWait(30);
    return w->grab();
}

bool writeFile(const QString& path, qint64 bytes) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(QByteArray(int(bytes), 'x'));
    return true;
}
}

class ContentTest : public QObject {
    Q_OBJECT
    QTranslator translator_;
    QTemporaryDir fixture_;
    QTemporaryDir empty_;
    QTemporaryDir many_;

    struct Win {
        std::unique_ptr<MainWindow> window;
        QTreeView* tree = nullptr;
        View* view = nullptr;
    };

    Win open(const QString& dir, bool dark = false) {
        Win w;
        QPalette p = QApplication::palette();
        if(dark) {
            p.setColor(QPalette::Window, QColor(32, 32, 32));
            p.setColor(QPalette::WindowText, QColor(240, 240, 240));
            p.setColor(QPalette::Base, QColor(32, 32, 32));
            p.setColor(QPalette::Text, QColor(240, 240, 240));
        }
        else {
            p.setColor(QPalette::Window, QColor(243, 243, 243));
            p.setColor(QPalette::WindowText, QColor(26, 26, 26));
            p.setColor(QPalette::Base, QColor(255, 255, 255));
            p.setColor(QPalette::Text, QColor(26, 26, 26));
        }
        QApplication::setPalette(p);
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath(dir.toUtf8().constData())));
        w.window->resize(1104, 642);
        w.window->currentPage()->setViewMode(Fm::FolderView::DetailedListMode);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.view = w.window->currentPage()->folderView();
        w.tree = qobject_cast<QTreeView*>(w.view->childView());
        return w;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid() && empty_.isValid() && many_.isValid());
        QDir d(fixture_.path());
        for(const char* n : {"Documentos", "Imagens", "Projetos"}) QVERIFY(d.mkdir(QString::fromUtf8(n)));
        QVERIFY(writeFile(d.filePath(QStringLiteral("apresentacao.pptx")), 90 * 1024));
        QVERIFY(writeFile(d.filePath(QStringLiteral("arquivo.zip")), 44 * 1024 + 100));
        QVERIFY(writeFile(d.filePath(QStringLiteral("notas.txt")), 1500));
        QVERIFY(writeFile(d.filePath(QStringLiteral("dados.csv")), 12 * 1024));
        QDir m(many_.path());
        for(int i = 0; i < 60; ++i) QVERIFY(writeFile(m.filePath(QStringLiteral("f%1.txt").arg(i, 3, 10, QLatin1Char('0'))), 10));
        // pt-BR strings of this front come from the compiled project catalogue
        QVERIFY2(translator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); }

    // ---- units: size / date / type ------------------------------------------------------
    void sizeText_data() {
        QTest::addColumn<quint64>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("0 B") << quint64(0) << QStringLiteral("0 KB");
        QTest::newRow("1 B") << quint64(1) << QStringLiteral("1 KB");
        QTest::newRow("1023 B") << quint64(1023) << QStringLiteral("1 KB");
        QTest::newRow("1 KB") << quint64(1024) << QStringLiteral("1 KB");
        QTest::newRow("1 KB+1") << quint64(1025) << QStringLiteral("2 KB");
        QTest::newRow("90 KB") << quint64(90 * 1024) << QStringLiteral("90 KB");
        QTest::newRow("1 MB") << quint64(1024 * 1024) << QStringLiteral("1.024 KB");
        QTest::newRow("1234 KB") << quint64(1234 * 1024) << QStringLiteral("1.234 KB");
        QTest::newRow("1 GB") << quint64(1024ull * 1024 * 1024) << QStringLiteral("1.048.576 KB");
    }
    void sizeText() {
        QFETCH(quint64, bytes);
        QFETCH(QString, text);
        QCOMPARE(explorerSizeText(bytes, QLocale(QLocale::Portuguese, QLocale::Brazil)), text);
    }
    void dateText() {
        const QDateTime t(QDate(2026, 11, 14), QTime(16, 35, 59));
        QCOMPARE(explorerDateText(t.toSecsSinceEpoch()), QStringLiteral("14/11/2026 16:35"));
        const QDateTime u(QDate(2026, 1, 5), QTime(7, 3));
        QCOMPARE(explorerDateText(u.toSecsSinceEpoch()), QStringLiteral("05/01/2026 07:03"));
    }
    void typeText_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("dir");
        QTest::addColumn<QString>("text");
        QTest::newRow("dir") << QStringLiteral("Documentos") << true << QStringLiteral("Pasta de arquivos");
        QTest::newRow("dir with dot") << QStringLiteral("v1.2") << true << QStringLiteral("Pasta de arquivos");
        QTest::newRow("pptx") << QStringLiteral("apresentação.pptx") << false << QStringLiteral("Arquivo PPTX");
        QTest::newRow("zip") << QStringLiteral("arquivo.zip") << false << QStringLiteral("Pasta compactada");
        QTest::newRow("txt") << QStringLiteral("notas.txt") << false << QStringLiteral("Documento de Texto");
        QTest::newRow("csv") << QStringLiteral("dados.csv") << false << QStringLiteral("Arquivo CSV");
        QTest::newRow("upper ext") << QStringLiteral("FOTO.JpG") << false << QStringLiteral("Arquivo JPG");
        QTest::newRow("no ext") << QStringLiteral("Makefile") << false << QStringLiteral("Arquivo");
    }
    void typeText() {
        QFETCH(QString, name);
        QFETCH(bool, dir);
        QFETCH(QString, text);
        QCOMPARE(explorerTypeText(name, dir), text);
    }

    // ---- real window: columns, header, rows ----------------------------------------------
    void columnsOrderLabelsAndWidths() {
        auto w = open(fixture_.path());
        QVERIFY(w.tree);
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        auto* h = w.tree->header();
        const QList<int> expect{Fm::FolderModel::ColumnFileName, Fm::FolderModel::ColumnFileMTime,
                                Fm::FolderModel::ColumnFileType, Fm::FolderModel::ColumnFileSize};
        QStringList labels;
        int vis = 0;
        for(int i = 0; i < h->count() && vis < 4; ++i) {
            const int logical = h->logicalIndex(i);
            if(h->isSectionHidden(logical)) continue;
            QCOMPARE(logical, expect.at(vis));
            labels << w.view->model()->headerData(logical, Qt::Horizontal).toString();
            ++vis;
        }
        QCOMPARE(labels, (QStringList{QStringLiteral("Nome"), QStringLiteral("Data de modificação"),
                                      QStringLiteral("Tipo"), QStringLiteral("Tamanho")}));
        QTRY_COMPARE(h->sectionSize(Fm::FolderModel::ColumnFileName), 256);
        QCOMPARE(h->sectionSize(Fm::FolderModel::ColumnFileMTime), 144);
        QCOMPARE(h->sectionSize(Fm::FolderModel::ColumnFileType), 120);
        QCOMPARE(h->sectionSize(Fm::FolderModel::ColumnFileSize), 80);
    }

    void cellTexts() {
        auto w = open(fixture_.path());
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        auto* m = w.view->model();
        QMap<QString, QStringList> rows; // name -> type,size
        for(int r = 0; r < m->rowCount(); ++r) {
            rows[m->index(r, Fm::FolderModel::ColumnFileName).data().toString()] =
                {m->index(r, Fm::FolderModel::ColumnFileType).data().toString(),
                 m->index(r, Fm::FolderModel::ColumnFileSize).data().toString(),
                 m->index(r, Fm::FolderModel::ColumnFileMTime).data().toString()};
        }
        QCOMPARE(rows.value(QStringLiteral("Documentos")).mid(0, 2), (QStringList{QStringLiteral("Pasta de arquivos"), QString()}));
        QCOMPARE(rows.value(QStringLiteral("apresentacao.pptx")).mid(0, 2), (QStringList{QStringLiteral("Arquivo PPTX"), QStringLiteral("90 KB")}));
        QCOMPARE(rows.value(QStringLiteral("arquivo.zip")).mid(0, 2), (QStringList{QStringLiteral("Pasta compactada"), QStringLiteral("45 KB")}));
        QCOMPARE(rows.value(QStringLiteral("notas.txt")).mid(0, 2), (QStringList{QStringLiteral("Documento de Texto"), QStringLiteral("2 KB")}));
        QVERIFY(QRegularExpression(QStringLiteral("^\\d\\d/\\d\\d/\\d{4} \\d\\d:\\d\\d$")).match(rows.value(QStringLiteral("notas.txt")).at(2)).hasMatch());
        const auto idx = m->index(0, Fm::FolderModel::ColumnFileSize);
        QCOMPARE(m->data(idx, Qt::TextAlignmentRole).toInt() & Qt::AlignRight, int(Qt::AlignRight));
    }

    void rowGeometryAndNoZebra() {
        auto w = open(fixture_.path());
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        QVERIFY(!w.tree->alternatingRowColors());
        const auto a = w.tree->visualRect(w.view->model()->index(0, 0));
        const auto b = w.tree->visualRect(w.view->model()->index(1, 0));
        QCOMPARE(a.height(), 28);
        QCOMPARE(b.top() - a.top(), 28);
        QCOMPARE(w.tree->iconSize(), QSize(16, 16));
    }

    void selectionHoverInactiveAndFocusPixels() {
        auto w = open(fixture_.path());
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        auto* vp = w.tree->viewport();
        auto* h = w.tree->header();
        const int xDate = h->sectionViewportPosition(Fm::FolderModel::ColumnFileMTime) + 140 - 1; // blank gap right of the date text
        auto rowTop = [&](int r) { return w.tree->visualRect(w.view->model()->index(r, 0)).top(); };
        // plain row: white, no zebra
        QImage img = grabSettled(vp).toImage();
        QCOMPARE(hex(img.pixelColor(xDate, rowTop(1) + 14)), QStringLiteral("#ffffff"));
        QCOMPARE(hex(img.pixelColor(xDate, rowTop(2) + 14)), QStringLiteral("#ffffff"));
        // hover on row 2
        QTest::mouseMove(vp, QPoint(xDate, rowTop(2) + 14));
        img = grabSettled(vp).toImage();
        QCOMPARE(hex(img.pixelColor(xDate, rowTop(2) + 14)), QStringLiteral("#d9eeff"));
        QCOMPARE(hex(img.pixelColor(xDate, rowTop(1) + 14)), QStringLiteral("#ffffff"));
        // selection of row 1 covers every column
        w.tree->selectionModel()->select(w.view->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::mouseMove(vp, QPoint(xDate, rowTop(4) + 14));
        img = grabSettled(vp).toImage();
        const int y = rowTop(1) + 14;
        const int total = h->length();
        for(const int x : {xDate, h->sectionViewportPosition(Fm::FolderModel::ColumnFileType) + 110, total - 10}) {
            QCOMPARE(hex(img.pixelColor(x, y)), QStringLiteral("#cce8ff"));
        }
        QCOMPARE(hex(img.pixelColor(total + 8, y)), QStringLiteral("#ffffff"));   // pill stops at the last column
        QCOMPARE(hex(img.pixelColor(xDate, rowTop(1) + 0)), QStringLiteral("#ffffff")); // 2 px inset above the pill
        QCOMPARE(hex(img.pixelColor(xDate, rowTop(1) + 4)), QStringLiteral("#cce8ff"));
        // hover + selected stays #cce8ff
        QTest::mouseMove(vp, QPoint(xDate, y));
        img = grabSettled(vp).toImage();
        QCOMPARE(hex(img.pixelColor(xDate, y)), QStringLiteral("#cce8ff"));
        // inactive window: grey pill (draw through the real style with the Active flag removed)
        {
            QStyleOptionViewItem opt;
            opt.initFrom(w.tree);
            opt.widget = w.tree;
            opt.index = w.view->model()->index(1, 0);
            opt.rect = w.tree->visualRect(opt.index);
            opt.state = QStyle::State_Selected | QStyle::State_Enabled; // no State_Active
            QImage canvas(vp->size(), QImage::Format_ARGB32);
            canvas.fill(Qt::white);
            QPainter p(&canvas);
            w.tree->style()->drawControl(QStyle::CE_ItemViewItem, &opt, &p, w.tree);
            p.end();
            QCOMPARE(hex(canvas.pixelColor(xDate, y)), QStringLiteral("#d9d9d9"));
        }
        // keyboard focus: 1px dark rectangle, no fill
        w.tree->selectionModel()->clearSelection();
        w.tree->selectionModel()->setCurrentIndex(w.view->model()->index(3, 0), QItemSelectionModel::NoUpdate);
        w.tree->setFocus();
        w.tree->setProperty("explorerKeyboardFocus", true);
        QTest::mouseMove(vp, QPoint(xDate, rowTop(6) + 14));
        img = grabSettled(vp).toImage();
        const int top = rowTop(3) + 2;
        QCOMPARE(hex(img.pixelColor(xDate, top)), QStringLiteral("#1b1b1b"));
        QCOMPARE(hex(img.pixelColor(xDate, top + 23)), QStringLiteral("#1b1b1b"));
        QCOMPARE(hex(img.pixelColor(xDate, top + 12)), QStringLiteral("#ffffff"));
    }

    void sizeColumnIsRightAligned() {
        auto w = open(fixture_.path());
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        int row = -1;
        for(int r = 0; r < w.view->model()->rowCount(); ++r)
            if(w.view->model()->index(r, 0).data().toString() == QLatin1String("apresentacao.pptx")) row = r;
        QVERIFY(row >= 0);
        auto* h = w.tree->header();
        const int left = h->sectionViewportPosition(Fm::FolderModel::ColumnFileSize);
        const int right = left + h->sectionSize(Fm::FolderModel::ColumnFileSize);
        const int top = w.tree->visualRect(w.view->model()->index(row, 0)).top();
        const QImage img = grabSettled(w.tree->viewport()).toImage();
        int minX = 10000, maxX = -1;
        for(int x = left; x < right; ++x)
            for(int y = top + 4; y < top + 24; ++y)
                if(img.pixelColor(x, y).lightness() < 200) { minX = qMin(minX, x); maxX = qMax(maxX, x); }
        QVERIFY(maxX > 0);
        QVERIFY2(right - 1 - maxX >= 4 && right - 1 - maxX <= 12, qPrintable(QStringLiteral("right gap %1").arg(right - 1 - maxX)));
        QVERIFY2(minX - left >= 25, qPrintable(QStringLiteral("left gap %1").arg(minX - left)));
        // secondary colour #6d6d6d for the unselected type/size text
        QColor darkest(255, 255, 255);
        for(int x = left; x < right; ++x)
            for(int y = top + 4; y < top + 24; ++y)
                if(img.pixelColor(x, y).lightness() < darkest.lightness()) darkest = img.pixelColor(x, y);
        // measured #6d6d6d. Phase 5 integration: the window now uses the embedded Selawik 9 pt, whose 1 px stems never
        // reach full ink (darkest pixel #707276 instead of #6d6d6d with the former fallback font). The tolerance stays 3
        // levels per channel, but the reference is the darkest pixel of the SAME string painted in #6d6d6d with the
        // SAME font on white (font-independent proof that the secondary colour is what is painted).
        const QString sizeText = w.view->model()->index(row, Fm::FolderModel::ColumnFileSize).data().toString();
        QImage ref(200, 30, QImage::Format_RGB32); ref.fill(Qt::white);
        { QPainter rp(&ref); rp.setFont(w.tree->font()); rp.setPen(QColor(0x6d, 0x6d, 0x6d)); rp.drawText(QRect(0, 0, 200, 30), Qt::AlignRight | Qt::AlignVCenter, sizeText); }
        QColor refDarkest(255, 255, 255);
        for(int y = 0; y < ref.height(); ++y) for(int x = 0; x < ref.width(); ++x)
            if(ref.pixelColor(x, y).lightness() < refDarkest.lightness()) refDarkest = ref.pixelColor(x, y);
        // Widget text is LCD-antialiased (colour fringes: darkest #707276), so the comparison is on the channel MEAN.
        const auto mean = [](const QColor& c) { return (c.red() + c.green() + c.blue()) / 3; };
        QVERIFY2(qAbs(mean(darkest) - mean(refDarkest)) <= 3,
                 qPrintable(QStringLiteral("view %1 vs painted-#6d6d6d reference %2").arg(hex(darkest), hex(refDarkest))));
    }

    void headerLooksLikeExplorer() {
        auto w = open(fixture_.path());
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        auto* h = w.tree->header();
        QVERIFY(h->height() >= 25 && h->height() <= 32);
        QImage img = grabSettled(h->viewport()).toImage();
        const int nameRight = h->sectionViewportPosition(Fm::FolderModel::ColumnFileName) + h->sectionSize(Fm::FolderModel::ColumnFileName) - 1;
        QCOMPARE(hex(img.pixelColor(nameRight, 10)), QStringLiteral("#e5e5e5"));    // column divider
        QCOMPARE(hex(img.pixelColor(nameRight - 40, 10)), QStringLiteral("#ffffff")); // no fill
        // hover: light blue section (A08-hover-*). Drawn through the header's real style with MouseOver set
        // (offscreen QTest::mouseMove does not reproduce QHeaderView's internal hover tracking).
        {
            QStyleOptionHeader opt;
            opt.initFrom(h);
            opt.rect = QRect(0, 0, 120, h->height());
            opt.state = QStyle::State_Enabled | QStyle::State_Active | QStyle::State_MouseOver;
            opt.section = Fm::FolderModel::ColumnFileType;
            opt.position = QStyleOptionHeader::Middle;
            QImage canvas(120, h->height(), QImage::Format_ARGB32);
            canvas.fill(Qt::white);
            QPainter p(&canvas);
            h->style()->drawControl(QStyle::CE_HeaderSection, &opt, &p, h);
            p.end();
            QCOMPARE(hex(canvas.pixelColor(50, 10)), QStringLiteral("#d9ebf9"));
            QCOMPARE(hex(canvas.pixelColor(119, 10)), QStringLiteral("#e5e5e5"));
        }
    }

    void sortArrowIsCenteredAtTop() {
        auto w = open(fixture_.path());
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        auto* h = w.tree->header();
        h->setSortIndicatorShown(true);
        h->setSortIndicator(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);
        const QImage img = grabSettled(h->viewport()).toImage();
        const int left = h->sectionViewportPosition(Fm::FolderModel::ColumnFileName);
        const int cx = left + h->sectionSize(Fm::FolderModel::ColumnFileName) / 2;
        int minX = 10000, maxX = -1, minY = 10000, maxY = -1;
        for(int x = cx - 30; x < cx + 30; ++x)
            for(int y = 0; y < 9; ++y)
                if(img.pixelColor(x, y).lightness() < 180) { minX = qMin(minX, x); maxX = qMax(maxX, x); minY = qMin(minY, y); maxY = qMax(maxY, y); }
        QVERIFY2(maxX > 0, "no arrow pixels in the top band");
        QVERIFY(qAbs((minX + maxX) / 2 - cx) <= 4);
        QVERIFY(minY <= 1 && maxY <= 8);
    }

    void scrollbarMatchesExplorer() {
        auto w = open(many_.path());
        QTRY_COMPARE(w.view->model()->rowCount(), 60);
        auto* sb = w.tree->verticalScrollBar();
        QTRY_VERIFY(sb->isVisible() && sb->maximum() > 0);
        QCOMPARE(sb->width(), 16);
        const QImage img = grabSettled(sb).toImage();
        QCOMPARE(hex(img.pixelColor(1, img.height() / 2 + 200 < img.height() ? img.height() - 5 : 5)), QStringLiteral("#f0f0f0"));
        // thumb at the top while idle: thin #858585 bar in the middle of the 16 px track
        QCOMPARE(hex(img.pixelColor(8, 30)), QStringLiteral("#858585"));
        QCOMPARE(hex(img.pixelColor(2, 30)), QStringLiteral("#f0f0f0"));
        // no arrow buttons: the thumb starts at the very top
        QCOMPARE(hex(img.pixelColor(8, 1)), QStringLiteral("#858585"));
    }

    void emptyFolderMessage() {
        auto w = open(empty_.path());
        QTRY_VERIFY(w.view->model()->rowCount() == 0);
        auto* label = w.view->findChild<QLabel*>(QStringLiteral("explorerEmptyLabel"));
        QVERIFY(label);
        QTRY_VERIFY(label->isVisible());
        QCOMPARE(label->text(), QStringLiteral("Esta pasta está vazia."));
        auto* vp = w.tree->viewport();
        const QPoint c = label->mapTo(vp, label->rect().center());
        QVERIFY(qAbs(c.x() - vp->width() / 2) <= 10);
        QVERIFY2(c.y() > 4 && c.y() < 40, qPrintable(QString::number(c.y())));   // viewport starts below the header
        const QImage img = grabSettled(vp).toImage();
        bool ink = false;
        for(int x = c.x() - 50; x < c.x() + 50 && !ink; ++x)
            for(int y = c.y() - 8; y < c.y() + 8; ++y)
                if(img.pixelColor(x, y).lightness() < 170) { ink = true; break; }
        QVERIFY(ink);
    }

    // Evidence (opt-in): EXPLORER_CONTENT_ARTIFACTS=<dir> saves 1104x642 window grabs of /tmp/mk-ref (if present) in both themes.
    void saveEvidence() {
        const QString out = qEnvironmentVariable("EXPLORER_CONTENT_ARTIFACTS");
        if(out.isEmpty() || !QFileInfo(QStringLiteral("/tmp/mk-ref")).isDir()) QSKIP("EXPLORER_CONTENT_ARTIFACTS or /tmp/mk-ref missing");
        QDir().mkpath(out);
        for(const bool dark : {false, true}) {
            auto w = open(QStringLiteral("/tmp/mk-ref"), dark);
            QTRY_VERIFY(w.view->model()->rowCount() > 5);
            const QString sel = QStringLiteral("apresentação.pptx");
            for(int r = 0; r < w.view->model()->rowCount(); ++r)
                if(w.view->model()->index(r, 0).data().toString() == sel)
                    w.tree->selectionModel()->select(w.view->model()->index(r, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            QTest::qWait(150);
            QVERIFY(w.window->grab().save(QDir(out).filePath(dark ? QStringLiteral("content-dark.png") : QStringLiteral("content-light.png"))));
        }
    }

    void darkThemeStaysLegible() {
        auto w = open(fixture_.path(), true);
        QTRY_COMPARE(w.view->model()->rowCount(), 7);
        auto* vp = w.tree->viewport();
        auto* h = w.tree->header();
        w.tree->selectionModel()->select(w.view->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        const int xDate = h->sectionViewportPosition(Fm::FolderModel::ColumnFileMTime) + 139;
        const int top = w.tree->visualRect(w.view->model()->index(1, 0)).top();
        QImage img = grabSettled(vp).toImage();
        const QColor bg = img.pixelColor(xDate, top + 40 < img.height() ? top + 30 + 28 * 4 : 5);
        const QColor sel = img.pixelColor(xDate, top + 14);
        QVERIFY2(bg.lightness() < 90, qPrintable(hex(bg)));
        QVERIFY2(sel.lightness() < 120 && sel != bg, qPrintable(hex(sel)));
        // text on the selected row must contrast with its pill
        const int nameLeft = h->sectionViewportPosition(Fm::FolderModel::ColumnFileName);
        int best = 0;
        for(int x = nameLeft + 20; x < nameLeft + 200; ++x)
            for(int y = top + 4; y < top + 24; ++y) best = qMax(best, qAbs(img.pixelColor(x, y).lightness() - sel.lightness()));
        QVERIFY2(best > 100, qPrintable(QString::number(best)));
        // header stays legible: divider/no light fill
        const QImage himg = grabSettled(h->viewport()).toImage();
        QVERIFY(himg.pixelColor(5, 10).lightness() < 90);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("ui-test"));
    const auto folderConfig = (config.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    ContentTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_content.moc"
