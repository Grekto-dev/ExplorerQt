// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 7 (hover): what Explorer does when the pointer is over an item, in each view mode and state.
// Reference: .state/p8/w7h-ref (VM Windows 11 pt-BR 100 %, measured with PIL on virsh screenshots; docs/fidelity/hover-states.md).
// Real offscreen window, real item views, real hover (QTest::mouseMove -> QCursor::pos), pixels read from the grabbed viewport.
// Runs at DPR 1 / 1.5 / 2 (QT_SCALE_FACTOR from CTest): colours are compared at the device pixel under the logical point.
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
#include <QListView>
#include <QHeaderView>
#include <QScrollBar>
#include <QPainter>
#include <QImage>
#include <QTranslator>
#include <QCursor>
#include <QItemSelectionModel>
#include <QStandardItemModel>
#include <QHelpEvent>
#include <QWheelEvent>
#include <QElapsedTimer>
#include <atomic>
#include <thread>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "settings.h"

using namespace PCManFM;

namespace {
constexpr qint64 kPaintLimitMs = 120;   // generous: one repaint of a 1100x700 viewport with 50 000 selected items (a handful of cells are visible)
QString hex(const QColor& c) { return c.name(QColor::HexRgb); }
bool writeFile(const QString& path, qint64 bytes) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(QByteArray(int(bytes), 'x'));
    return true;
}
// re-grabs (up to ~1.5 s) until the pixel under `p` has the wanted colour: hover events are queued and a fractional-DPR repaint is slow
QImage grabUntil(QWidget* w, const QPoint& p, const QColor& want) {
    QImage img;
    for(int i = 0; i < 30; ++i) {
        QCoreApplication::processEvents();
        QTest::qWait(i ? 50 : 40);
        img = w->grab().toImage();
        const QColor c = img.pixelColor(int(std::floor((p.x() + 0.5) * img.devicePixelRatio())), int(std::floor((p.y() + 0.5) * img.devicePixelRatio())));
        if(c == want) break;
    }
    return img;
}
QImage grabSettled(QWidget* w) {
    QCoreApplication::processEvents();
    QTest::qWait(40);
    return w->grab().toImage();
}
// colour of the device pixel under a logical point (a grab carries the widget's device pixel ratio)
QColor at(const QImage& img, const QPoint& p) {
    const double r = img.devicePixelRatio();
    return img.pixelColor(int(std::floor((p.x() + 0.5) * r)), int(std::floor((p.y() + 0.5) * r)));
}
// true when a device pixel within 1 logical pixel of `p` (horizontally or vertically) has the colour (1 px borders land between device
// pixels at 1.5x); at DPR 1 it is the exact pixel
bool nearColor(const QImage& img, const QPoint& p, const QColor& c, int tol = 0) {
    const double r = img.devicePixelRatio();
    const int span = r == 1.0 ? 0 : int(std::ceil(r));
    const int cx = int(std::floor((p.x() + 0.5) * r)), cy = int(std::floor((p.y() + 0.5) * r));
    for(int dy = -span; dy <= span; ++dy)
        for(int dx = -span; dx <= span; ++dx) {
            const QColor q = img.pixelColor(cx + dx, cy + dy);
            if(qAbs(q.red() - c.red()) <= tol && qAbs(q.green() - c.green()) <= tol && qAbs(q.blue() - c.blue()) <= tol) return true;
        }
    return false;
}
bool sameColor(const QColor& a, const QColor& b, int tol) {
    return qAbs(a.red() - b.red()) <= tol && qAbs(a.green() - b.green()) <= tol && qAbs(a.blue() - b.blue()) <= tol;
}
}

// A reader blocked in open(2) of a FIFO only returns once a writer shows up. A fixed code would never block; the code before the fix
// hangs, and this watchdog (a writer arriving after `afterMs`) turns that hang into a measurable delay instead of a stuck test run.
class FifoWriter {
public:
    explicit FifoWriter(QStringList paths, int afterMs = 1500) : paths_(std::move(paths)) {
        thread_ = std::thread([this, afterMs] {
            for(int waited = 0; waited < afterMs && !stop_; waited += 10) usleep(10 * 1000);
            for(int round = 0; round < 60 && !stop_; ++round) {
                for(const QString& p : paths_) {
                    const int fd = ::open(p.toLocal8Bit().constData(), O_WRONLY | O_NONBLOCK);   // ENXIO while nobody reads
                    if(fd >= 0) { released_ = true; ::close(fd); }
                }
                usleep(20 * 1000);
            }
        });
    }
    ~FifoWriter() { stop_ = true; thread_.join(); }
    bool released() const { return released_; }
private:
    QStringList paths_;
    std::atomic<bool> stop_{false}, released_{false};
    std::thread thread_;
};

class HoverTest : public QObject {
    Q_OBJECT
    QTranslator translator_;
    QTemporaryDir fixture_;

    struct Win {
        std::unique_ptr<MainWindow> window;
        View* view = nullptr;
        QAbstractItemView* child = nullptr;
    };

    Win open(bool dark, const char* mode, const QString& dir = QString(), int height = 700) {
        Win w;
        QPalette p = QApplication::palette();
        const QColor bg = dark ? QColor(32, 32, 32) : QColor(255, 255, 255), fg = dark ? QColor(240, 240, 240) : QColor(26, 26, 26);
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
        p.setColor(QPalette::WindowText, fg);
        p.setColor(QPalette::Base, bg);
        p.setColor(QPalette::Text, fg);
        QApplication::setPalette(p);
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath((dir.isEmpty() ? fixture_.path() : dir).toUtf8().constData())));
        w.window->resize(1104, height);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        QTest::qWaitForWindowActive(w.window.get());
        w.view = w.window->currentPage()->folderView();
        QTest::qWait(150);
        if(!explorerApplyViewMode(w.window->currentPage(), mode)) return w;
        w.view = w.window->currentPage()->folderView();
        w.child = w.view->childView();
        QTest::qWait(250);
        return w;
    }
    // the plate rectangle of one item in the viewport of the current child view (the very geometry production paints)
    QRect plateOf(const Win& w, int row) const {
        const QModelIndex idx = w.view->model()->index(row, 0);
        if(auto* tree = qobject_cast<QTreeView*>(w.child)) {
            const QRect cell = tree->visualRect(idx);
            const int left = tree->header()->sectionViewportPosition(Fm::FolderModel::ColumnFileName);
            return QRect(left, cell.top() + 2, tree->header()->length() - 4, cell.height() - 4);
        }
        auto* list = qobject_cast<QListView*>(w.child);
        if(list->viewMode() == QListView::IconMode) return explorerCellPlateRect(list, idx);
        return list->visualRect(idx).adjusted(0, 2, 0, -2);
    }
    // a blank spot of the plate: icon modes (tall plates) above the icon; row-like plates (<= 32 px) just inside the left edge. The left edge
    // of a plate at the viewport's left side is not used for the pointer in the icon modes (offscreen routes x < 4 to the splitter).
    static QPoint inside(const QRect& plate) { return plate.height() > 40 ? QPoint(plate.center().x(), plate.top() + 1) : QPoint(plate.left() + 3, plate.center().y()); }
    static QPoint borderPt(const QRect& plate) { return QPoint(plate.left(), plate.center().y()); }
    static QPoint pointerOn(const QRect& plate) { return plate.center(); }   // anywhere on the plate lights it (over the icon/label too)
    // The pointer is real (QTest::mouseMove -> QCursor::pos -> View::eventFilter) at DPR 1. The offscreen screen is 800x600 DEVICE pixels, so
    // at 1.5x / 2x most of a 1104x700 window lies outside the screen and the platform delivers no pointer events there: those runs drive the
    // very same state (the explorerHoverRow property the filter keeps) directly and exercise the DPR-dependent part, the painting.
    bool realPointer() const { return qFuzzyCompare(QGuiApplication::primaryScreen()->devicePixelRatio(), 1.0); }
    void hoverRow(Win& w, int row, const QPoint& vp) {
        if(realPointer()) {
            QTest::mouseMove(w.child->viewport(), vp);
            QTest::qWait(30);
        }
        else {
            w.child->setProperty("explorerHoverRow", row + 1);
            w.child->viewport()->update();
        }
    }
    // the pointer leaves the list altogether (the title strip). An X11 pointer leaving the viewport sends it a Leave; the offscreen platform
    // does not always, so the same event is delivered.
    void away(Win& w) {
        if(realPointer()) {
            QTest::mouseMove(w.window.get(), QPoint(300, 8));
            QTest::qWait(30);
        }
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(w.child->viewport(), &leave);
        QTest::qWait(30);
    }
    QModelIndex rowIdx(const Win& w, int row) const { return w.view->model()->index(row, 0); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        for(const char* n : {"Alfa", "Beta", "Gama"}) QVERIFY(d.mkdir(QString::fromUtf8(n)));
        QVERIFY(writeFile(d.filePath(QStringLiteral("codigo.py")), 10));
        QVERIFY(writeFile(d.filePath(QStringLiteral("notas.txt")), 602));
        QVERIFY(writeFile(d.filePath(QStringLiteral("musica.mp3")), 4096));
        QVERIFY(writeFile(d.filePath(QStringLiteral("relatorio.txt")), 5002));
        QImage img(256, 180, QImage::Format_RGB32);
        img.fill(QColor(30, 90, 200));
        QVERIFY(img.save(d.filePath(QStringLiteral("foto-azul.png"))));
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));   // the measured pt-BR text; infoTipIsTranslated switches it for English
        QVERIFY2(translator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); }

    // ---- plate: colour, extent, shape, cursor, in every mode -------------------------------------------------------------------
    void hoverPlateInEveryMode_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("mode");
        for(const bool dark : {false, true})
            for(const char* m : {"xl", "l", "m", "s", "list", "details"})
                QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(QLatin1String(dark ? "dark" : "light"), QLatin1String(m)))) << dark << QString::fromLatin1(m);
    }
    void hoverPlateInEveryMode() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode.toLatin1().constData());
        QVERIFY(w.child);
        QTRY_VERIFY(w.view->model()->rowCount() >= 8);
        const ExplorerContentTokens t = explorerContentTokens(dark);
        const QColor bg = t.background;
        const QRect plate1 = plateOf(w, 1), plate2 = plateOf(w, 2);
        QVERIFY2(plate1.isValid() && plate1.height() >= 16, qPrintable(QStringLiteral("plate %1,%2 %3x%4").arg(plate1.x()).arg(plate1.y()).arg(plate1.width()).arg(plate1.height())));
        away(w);
        QImage img = grabSettled(w.child->viewport());
        QCOMPARE(hex(at(img, inside(plate1))), hex(bg));   // no pointer, no plate
        // Windows: the arrow stays an arrow over items (cursor measured in the VM screenshots)
        QCOMPARE(w.child->viewport()->cursor().shape(), Qt::ArrowCursor);

        hoverRow(w, 1, pointerOn(plate1));
        img = grabUntil(w.child->viewport(), inside(plate1), t.hover);
        QCOMPARE(hex(at(img, inside(plate1))), hex(t.hover));                                       // lit
        QCOMPARE(hex(at(img, QPoint(plate1.center().x(), plate1.bottom() + 3))), hex(bg));          // nothing below the plate
        QCOMPARE(hex(at(img, inside(plate2))), hex(bg));                                            // neighbour stays dark/white
        // the plate has no border (hover is a plain fill): the edge pixel is the fill
        if(img.devicePixelRatio() == 1.0) QCOMPARE(hex(at(img, borderPt(plate1))), hex(t.hover));
        // a soft corner: ONE blended pixel, never the fill or the background
        {
            const QColor corner = at(img, plate1.topLeft());
            QVERIFY2(corner != t.hover && corner != bg, qPrintable(hex(corner)));
        }

        away(w);   // the pointer left the items: nothing lit
        img = grabSettled(w.child->viewport());
        QCOMPARE(hex(at(img, inside(plate1))), hex(bg));
    }

    // Windows lights the WHOLE item in the icon modes (icon + label), not only the label
    void iconModePlateCoversIconAndLabel_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("mode");
        for(const bool dark : {false, true})
            for(const char* m : {"xl", "l", "m"})
                QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(QLatin1String(dark ? "dark" : "light"), QLatin1String(m)))) << dark << QString::fromLatin1(m);
    }
    void iconModePlateCoversIconAndLabel() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode.toLatin1().constData());
        auto* list = qobject_cast<QListView*>(w.child);
        QVERIFY(list);
        QTRY_VERIFY(w.view->model()->rowCount() >= 8);
        const QRect plate = plateOf(w, 1);
        const QRect cell = list->visualRect(rowIdx(w, 1));
        const int iconH = list->iconSize().height();
        QVERIFY2(plate.height() > iconH, qPrintable(QStringLiteral("plate %1 tall, icon %2").arg(plate.height()).arg(iconH)));   // icon AND label
        QVERIFY2(plate.left() >= cell.left() && plate.right() <= cell.right() + 1 && plate.top() >= cell.top(), "plate inside its cell");
        const ExplorerContentTokens t = explorerContentTokens(dark);
        hoverRow(w, 1, pointerOn(plate));
        const QImage img = grabUntil(w.child->viewport(), inside(plate), t.hover);
        // above the icon (cell margin) and beside it: lit; below the label: not
        QCOMPARE(hex(at(img, QPoint(plate.center().x(), plate.top() + 1))), hex(t.hover));
        QCOMPARE(hex(at(img, QPoint(plate.left() + 2, plate.top() + iconH / 2))), hex(t.hover));
        QCOMPARE(hex(at(img, QPoint(plate.center().x(), plate.bottom() - 1))), hex(t.hover));
        QCOMPARE(hex(at(img, QPoint(plate.center().x(), plate.bottom() + 3))), hex(t.background));
    }

    // ---- selected / current / hovered selected / inactive window ---------------------------------------------------------------
    void selectedStates_data() { hoverPlateInEveryMode_data(); }
    void selectedStates() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode.toLatin1().constData());
        QVERIFY(w.child);
        QTRY_VERIFY(w.view->model()->rowCount() >= 8);
        const ExplorerContentTokens t = explorerContentTokens(dark);
        const int tol = 0;
        auto* sel = w.child->selectionModel();
        w.child->setFocus();
        sel->select(rowIdx(w, 1), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        sel->select(rowIdx(w, 2), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        sel->setCurrentIndex(rowIdx(w, 2), QItemSelectionModel::NoUpdate);
        const QRect p1 = plateOf(w, 1), p2 = plateOf(w, 2), p3 = plateOf(w, 3);
        away(w);
        QImage img = grabSettled(w.child->viewport());
        const bool one = img.devicePixelRatio() == 1.0;
        auto check = [&](const char* what, const QRect& plate, const QColor& fill, const QColor& border) {
            QVERIFY2(sameColor(at(img, inside(plate)), fill, tol), qPrintable(QStringLiteral("%1 fill %2 want %3").arg(QLatin1String(what), hex(at(img, inside(plate))), hex(fill))));
            QVERIFY2(one ? sameColor(at(img, borderPt(plate)), border, 0) : nearColor(img, borderPt(plate), border, 28),
                     qPrintable(QStringLiteral("%1 border %2 want %3").arg(QLatin1String(what), hex(at(img, borderPt(plate))), hex(border))));
        };
        // 1: selected, NOT current: its own fill, the accent border;  2: selected + current: the strong (black / light grey) border
        check("selected non-current", p1, t.selectedNonCurrent, t.selectedBorder);
        check("selected current", p2, t.selectedActive, t.selectedBorderCurrent);
        QCOMPARE(hex(at(img, inside(p3))), hex(t.background));

        // hovering a selected non-current item: the current-style border, fill of the active selection (hover == selected, measured)
        hoverRow(w, 1, pointerOn(p1));
        img = grabSettled(w.child->viewport());
        check("selected + hover", p1, t.selectedActive, t.selectedBorderCurrent);
        check("current while the other is hovered", p2, t.selectedActive, t.selectedBorderCurrent);
        // hovering an unselected item while two are selected: only the hover fill, no border
        hoverRow(w, 3, pointerOn(p3));
        img = grabUntil(w.child->viewport(), inside(p3), t.hover);
        QVERIFY2(sameColor(at(img, inside(p3)), t.hover, 0), qPrintable(hex(at(img, inside(p3)))));
        check("selected non-current again", p1, t.selectedNonCurrent, t.selectedBorder);
        away(w);

        // inactive window: another top-level takes the activation
        QWidget other;
        other.setGeometry(w.window->x() + 1150, w.window->y(), 200, 100);
        other.show();
        other.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        QTRY_VERIFY(!w.window->isActiveWindow());
        away(w);
        img = grabSettled(w.child->viewport());
        check("inactive selected 1", p1, t.selectedInactive, t.selectedBorderInactive);
        check("inactive selected 2", p2, t.selectedInactive, t.selectedBorderInactive);
        // hover still works in an inactive window: a selected item takes the ACTIVE look, an unselected one the hover fill (measured)
        hoverRow(w, 1, pointerOn(p1));
        img = grabSettled(w.child->viewport());
        check("inactive hover selected", p1, t.selectedActive, t.selectedBorderCurrent);
        hoverRow(w, 3, pointerOn(p3));
        img = grabUntil(w.child->viewport(), inside(p3), t.hover);
        QVERIFY2(sameColor(at(img, inside(p3)), t.hover, 0), qPrintable(hex(at(img, inside(p3)))));
        check("inactive selected again", p1, t.selectedInactive, t.selectedBorderInactive);
    }

    // ---- Details: the plate is the WHOLE row (every column), also when the pointer is over another column or beyond the last one ----
    void detailsHoverIsTheWholeRow_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void detailsHoverIsTheWholeRow() {
        QFETCH(bool, dark);
        auto w = open(dark, "details");
        auto* tree = qobject_cast<QTreeView*>(w.child);
        QVERIFY(tree);
        QTRY_VERIFY(w.view->model()->rowCount() >= 8);
        const ExplorerContentTokens t = explorerContentTokens(dark);
        auto* h = tree->header();
        const QRect plate = plateOf(w, 3);
        const int y = plate.center().y();
        for(const int col : {int(Fm::FolderModel::ColumnFileName), int(Fm::FolderModel::ColumnFileMTime), int(Fm::FolderModel::ColumnFileType), int(Fm::FolderModel::ColumnFileSize)}) {
            hoverRow(w, 3, QPoint(h->sectionViewportPosition(col) + 20, y));
            const QImage img = grabUntil(tree->viewport(), QPoint(h->sectionViewportPosition(Fm::FolderModel::ColumnFileMTime) + h->sectionSize(Fm::FolderModel::ColumnFileMTime) - 6, y), t.hover);
            for(const int c2 : {int(Fm::FolderModel::ColumnFileMTime), int(Fm::FolderModel::ColumnFileSize)}) {
                const QPoint p(h->sectionViewportPosition(c2) + h->sectionSize(c2) - 6, y);
                QCOMPARE(hex(at(img, p)), hex(t.hover));
            }
            QCOMPARE(hex(at(img, QPoint(h->length() + 12, y))), hex(t.background));   // not beyond the last column
        }
        // the empty area under the last row lights nothing, and the row above/below stays dark
        hoverRow(w, -1, QPoint(plate.center().x(), tree->viewport()->height() - 8));
        const QImage img = grabSettled(tree->viewport());
        QCOMPARE(hex(at(img, QPoint(h->sectionViewportPosition(Fm::FolderModel::ColumnFileMTime) + h->sectionSize(Fm::FolderModel::ColumnFileMTime) - 6, y))), hex(t.background));
    }

    // ---- infotip text ------------------------------------------------------------------------------------------------------------
    void infoTipSizeText_data() {
        QTest::addColumn<quint64>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("7") << quint64(7) << "7 bytes";
        QTest::newRow("602") << quint64(602) << "602 bytes";
        QTest::newRow("1023") << quint64(1023) << "1023 bytes";
        QTest::newRow("4096") << quint64(4096) << "4,00 KB";
        QTest::newRow("13459") << quint64(13459) << "13,1 KB";
        QTest::newRow("5002") << quint64(5002) << "4,88 KB";
        QTest::newRow("602 KB") << quint64(602 * 1024) << "602 KB";
        QTest::newRow("1.5 MB") << quint64(1536 * 1024) << "1,50 MB";
    }
    void infoTipSizeText() {
        QFETCH(quint64, bytes);
        QFETCH(QString, text);
        QCOMPARE(explorerInfoTipSize(bytes, QLocale(QLocale::Portuguese, QLocale::Brazil)), text);
    }
    void infoTipTextMatchesTheVm() {
        const qint64 m = QDateTime(QDate(2026, 11, 25), QTime(21, 26)).toSecsSinceEpoch();
        const QString date = QStringLiteral("25/11/2026 21:26");
        const QLocale pt(QLocale::Portuguese, QLocale::Brazil);
        // measured in the VM (dark-tip-type-*.png): one line per property, "Tipo:" for documents, "Tipo de item:" for images and media
        QCOMPARE(explorerInfoTipText(QStringLiteral("codigo.py"), false, 10, m, m, QString()),
                 QStringLiteral("Tipo: Arquivo PY\nTamanho: 10 bytes\nData de modificação: ") + date);
        QCOMPARE(explorerInfoTipText(QStringLiteral("notas.txt"), false, 602, m, m, QString()),
                 QStringLiteral("Tipo: Documento de Texto\nTamanho: 602 bytes\nData de modificação: ") + date);
        QCOMPARE(explorerInfoTipText(QStringLiteral("arquivo.zip"), false, 142, m, m, QString()),
                 QStringLiteral("Tipo: Pasta compactada\nTamanho: 142 bytes\nData de modificação: ") + date);
        QCOMPARE(explorerInfoTipText(QStringLiteral("planilha.csv"), false, 13, m, m, QString()),
                 QStringLiteral("Tipo: Arquivo CSV\nTamanho: 13 bytes\nData de modificação: ") + date);
        QCOMPARE(explorerInfoTipText(QStringLiteral("musica.mp3"), false, 4096, m, m, QString()),
                 QStringLiteral("Tipo de item: Arquivo MP3\nTamanho: 4,00 KB"));
        // image: the dimensions come from the file itself
        const QString png = fixture_.path() + QStringLiteral("/foto-azul.png");
        const qint64 pngSize = QFileInfo(png).size();
        // (the header is read by a bounded worker: a loaded machine may need a second try for the first call)
        const QString wantPng = QStringLiteral("Tipo de item: Arquivo PNG\nDimensões: 256 x 180\nTamanho: ") + explorerInfoTipSize(quint64(pngSize), pt);
        QString gotPng;
        for(int i = 0; i < 20 && gotPng != wantPng; ++i) gotPng = explorerInfoTipText(QStringLiteral("foto-azul.png"), false, quint64(pngSize), m, m, png);
        QCOMPARE(gotPng, wantPng);
        // folders: creation date and, for an empty one, "Pasta vazia" (measured); the listing of a non-empty folder is NOT measured
        const QString empty = fixture_.path() + QStringLiteral("/Alfa");
        QString gotEmpty;
        for(int i = 0; i < 20 && !gotEmpty.endsWith(QStringLiteral("Pasta vazia")); ++i) gotEmpty = explorerInfoTipText(QStringLiteral("Alfa"), true, 0, m, m, empty);
        QCOMPARE(gotEmpty, QStringLiteral("Data da criação: ") + date + QStringLiteral("\nPasta vazia"));
        QCOMPARE(explorerInfoTipText(QStringLiteral("Alfa"), true, 0, m, m, QString()), QStringLiteral("Data da criação: ") + date);
    }
    void modelServesTheInfoTip() {
        auto w = open(false, "details");
        QTRY_VERIFY(w.view->model()->rowCount() >= 8);
        int row = -1;
        for(int r = 0; r < w.view->model()->rowCount(); ++r)
            if(w.view->model()->index(r, 0).data().toString() == QLatin1String("notas.txt")) row = r;
        QVERIFY(row >= 0);
        for(const int col : {0, 1, 2, 3}) {
            const QString tip = w.view->model()->index(row, col).data(Qt::ToolTipRole).toString();
            QVERIFY2(tip.startsWith(QStringLiteral("Tipo: Documento de Texto\nTamanho: 602 bytes\nData de modificação: ")), qPrintable(tip));
        }
    }

    // ---- F-02: the infotip never blocks the GUI thread on what a name only claims to be -------------------------------------------
    void infoTipIgnoresSpecialFilesAndHugeFolders() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString fifoPng = dir.filePath(QStringLiteral("foto.png")), fifoTxt = dir.filePath(QStringLiteral("nota.txt"));
        const QString linkPng = dir.filePath(QStringLiteral("atalho.png")), zeroPng = dir.filePath(QStringLiteral("zero.png"));
        QVERIFY(::mkfifo(fifoPng.toLocal8Bit().constData(), 0600) == 0);
        QVERIFY(::mkfifo(fifoTxt.toLocal8Bit().constData(), 0600) == 0);
        QVERIFY(QFile::link(fifoPng, linkPng));                      // a link to a FIFO is no safer than the FIFO
        QVERIFY(QFile::link(QStringLiteral("/dev/zero"), zeroPng));   // a device
        const qint64 m = QDateTime(QDate(2026, 11, 25), QTime(21, 26)).toSecsSinceEpoch();
        FifoWriter release({fifoPng});
        for(const QString& path : {fifoPng, fifoTxt, linkPng, zeroPng}) {
            QElapsedTimer t;
            t.start();
            const QString tip = explorerInfoTipText(QFileInfo(path).fileName(), false, 0, m, m, path);
            QVERIFY2(t.elapsed() < 200, qPrintable(QStringLiteral("%1 took %2 ms").arg(path).arg(t.elapsed())));
            QVERIFY2(!tip.contains(QStringLiteral("Dimensões")), qPrintable(tip));
            QVERIFY2(tip.contains(QStringLiteral("Tamanho: ")), qPrintable(tip));
        }
        QVERIFY2(!release.released(), "the reader of the FIFO blocked until a writer came");
        // a valid PNG header on a 300 MiB file: bigger than any thumbnail-worthy image is allowed to be read for a tip
        const QString big = dir.filePath(QStringLiteral("enorme.png"));
        QImage img(8, 6, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(big));
        QString small;
        for(int i = 0; i < 20 && !small.contains(QStringLiteral("Dimensões")); ++i) small = explorerInfoTipText(QStringLiteral("enorme.png"), false, 10, m, m, big);
        QVERIFY2(small.contains(QStringLiteral("Dimensões: 8 x 6")), qPrintable(small));
        QVERIFY(QFile(big).resize(300LL * 1024 * 1024));
        QElapsedTimer t;
        t.start();
        const QString huge = explorerInfoTipText(QStringLiteral("enorme.png"), false, 10, m, m, big);
        QVERIFY2(t.elapsed() < 200, qPrintable(QString::number(t.elapsed())));
        QVERIFY2(!huge.contains(QStringLiteral("Dimensões")), qPrintable(huge));
        // a folder with 100 000 entries: never listed by the GUI thread
        const QString crowd = dir.filePath(QStringLiteral("cheia"));
        QVERIFY(QDir().mkdir(crowd));
        for(int i = 0; i < 100000; ++i) {
            const QByteArray f = (crowd + QStringLiteral("/f%1").arg(i)).toLocal8Bit();
            const int fd = ::open(f.constData(), O_WRONLY | O_CREAT, 0600);
            QVERIFY(fd >= 0);
            ::close(fd);
        }
        t.start();
        const QString full = explorerInfoTipText(QStringLiteral("cheia"), true, 0, m, m, crowd);
        QVERIFY2(t.elapsed() < 200, qPrintable(QString::number(t.elapsed())));
        QVERIFY2(!full.contains(QStringLiteral("Pasta vazia")), qPrintable(full));
        QVERIFY(full.startsWith(QStringLiteral("Data da criação: ")));
        // and an empty one still says so, a folder with only a hidden entry does not
        QVERIFY(QDir().mkdir(dir.filePath(QStringLiteral("vazia"))));
        QString gotVazia;
        for(int i = 0; i < 20 && !gotVazia.endsWith(QStringLiteral("Pasta vazia")); ++i) gotVazia = explorerInfoTipText(QStringLiteral("vazia"), true, 0, m, m, dir.filePath(QStringLiteral("vazia")));
        QVERIFY(gotVazia.endsWith(QStringLiteral("Pasta vazia")));
        QVERIFY(QDir().mkdir(dir.filePath(QStringLiteral("oculta"))));
        QVERIFY(writeFile(dir.filePath(QStringLiteral("oculta/.segredo")), 1));
        QVERIFY(!explorerInfoTipText(QStringLiteral("oculta"), true, 0, m, m, dir.filePath(QStringLiteral("oculta"))).contains(QStringLiteral("Pasta vazia")));
    }
    // the real handler: the help event the view receives over the item of a FIFO named .png
    void helpEventOverAFifoReturnsAtOnce() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString fifo = dir.filePath(QStringLiteral("foto.png"));
        QVERIFY(::mkfifo(fifo.toLocal8Bit().constData(), 0600) == 0);
        QVERIFY(writeFile(dir.filePath(QStringLiteral("a.txt")), 5));
        auto w = open(false, "details", dir.path());
        QVERIFY(w.child);
        QTRY_VERIFY(w.view->model()->rowCount() == 2);
        int row = -1;
        for(int r = 0; r < 2; ++r) if(rowIdx(w, r).data().toString() == QLatin1String("foto.png")) row = r;
        QVERIFY(row >= 0);
        const QPoint pos = w.child->visualRect(rowIdx(w, row)).center();
        FifoWriter release({fifo});
        QHelpEvent ev(QEvent::ToolTip, pos, w.child->viewport()->mapToGlobal(pos));
        QElapsedTimer t;
        t.start();
        QApplication::sendEvent(w.child->viewport(), &ev);
        const qint64 ms = t.elapsed();
        QVERIFY2(ms < 200, qPrintable(QString::number(ms)));
        QVERIFY(!release.released());
        QElapsedTimer t2;
        t2.start();
        const QString tip = rowIdx(w, row).data(Qt::ToolTipRole).toString();
        QVERIFY2(t2.elapsed() < 200, qPrintable(QString::number(t2.elapsed())));
        QVERIFY2(!tip.isEmpty() && !tip.contains(QStringLiteral("Dimensões")), qPrintable(tip));
    }

    // ---- F-01: a repaint does work for what is visible, not for everything selected -----------------------------------------------
    void selectAllRepaintCostsTheVisibleItems() {
        QStandardItemModel model;
        for(int i = 0; i < 50000; ++i)
            model.appendRow(new QStandardItem(QStringLiteral("Relatório de vendas do trimestre número %1 versão final revisada.txt").arg(i)));
        QListView list;
        list.setViewMode(QListView::IconMode);
        list.setResizeMode(QListView::Adjust);
        list.setUniformItemSizes(true);
        list.setIconSize(QSize(96, 96));
        list.setGridSize(QSize(116, 132));
        list.setMovement(QListView::Static);
        list.setSelectionMode(QAbstractItemView::ExtendedSelection);
        list.setModel(&model);
        list.resize(1100, 700);
        list.show();
        QVERIFY(QTest::qWaitForWindowExposed(&list));
        list.selectAll();
        QCOMPARE(list.selectionModel()->selectedRows().size(), 50000);
        QImage img(list.viewport()->size(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::white);
        const QRegion clip(list.viewport()->rect());
        {
            QPainter warm(&img);
            explorerPaintCellPlates(&list, &warm, clip);   // the first one also lays the 50 000 cells out
        }
        QElapsedTimer t;
        t.start();
        for(int i = 0; i < 3; ++i) {
            QPainter p(&img);
            explorerPaintCellPlates(&list, &p, clip);
        }
        const qint64 perPaint = t.elapsed() / 3;
        qInfo() << "repaint with 50 000 selected items:" << perPaint << "ms";
        QVERIFY2(perPaint < kPaintLimitMs, qPrintable(QStringLiteral("%1 ms per repaint").arg(perPaint)));
        // the plates of the visible cells are there
        const ExplorerContentTokens tk = explorerContentTokens(false);
        const QRect first = explorerCellPlateRect(&list, model.index(0, 0));
        QVERIFY(first.isValid());
        QVERIFY(img.pixelColor(first.center()).isValid());
        QVERIFY2(sameColor(img.pixelColor(first.left() + 4, first.top() + 1), tk.selectedNonCurrent, 40) || sameColor(img.pixelColor(first.left() + 4, first.top() + 1), tk.selectedActive, 40)
                 || img.pixelColor(first.left() + 4, first.top() + 1) != QColor(Qt::white),
                 "a selected visible cell has its plate");
        // a clip below every cell paints and costs nothing
        QImage empty(list.viewport()->size(), QImage::Format_ARGB32_Premultiplied);
        empty.fill(Qt::white);
        QPainter pe(&empty);
        t.start();
        explorerPaintCellPlates(&list, &pe, QRegion(QRect(0, 900, 100, 10)));
        QVERIFY2(t.elapsed() < kPaintLimitMs, qPrintable(QString::number(t.elapsed())));
    }

    // ---- F-04: the hovered item follows the pointer even when no pointer event arrives --------------------------------------------
    int hoverUnderCursor(const Win& w) const {
        return explorerHoverRowAt(w.child, w.child->viewport()->mapFromGlobal(QCursor::pos()));
    }
    void hoverFollowsAWheelScroll_data() {
        QTest::addColumn<QString>("mode");
        for(const char* m : {"details", "m", "l"}) QTest::newRow(m) << QString::fromLatin1(m);
    }
    void hoverFollowsAWheelScroll() {
        if(!realPointer()) QSKIP("real pointer events need DPR 1 on the 800x600 offscreen screen");
        QFETCH(QString, mode);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for(int i = 0; i < 300; ++i) QVERIFY(writeFile(dir.filePath(QStringLiteral("arquivo-%1.txt").arg(i, 3, 10, QLatin1Char('0'))), 3));
        auto w = open(false, mode.toLatin1().constData(), dir.path(), 520);
        QVERIFY(w.child);
        QTRY_VERIFY(w.view->model()->rowCount() == 300);
        const QPoint pos = plateOf(w, 3).center();
        QTest::mouseMove(w.child->viewport(), pos);
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), hoverUnderCursor(w));
        const int before = w.child->property("explorerHoverRow").toInt();
        QVERIFY(before > 0);
        const QPoint globalBefore = QCursor::pos();
        QWheelEvent wheel(QPointF(pos), QPointF(w.child->viewport()->mapToGlobal(pos)), QPoint(), QPoint(0, -120 * 4), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(w.child->viewport(), &wheel);
        QVERIFY2(w.child->verticalScrollBar()->value() > 0, "the wheel scrolled");
        QCOMPARE(QCursor::pos(), globalBefore);   // the pointer did not move: no pointer event will come
        const int want = hoverUnderCursor(w);
        QVERIFY2(want != before, "another item is under the pointer now");
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), want);
    }
    void hoverFollowsAModeChange() {
        if(!realPointer()) QSKIP("real pointer events need DPR 1 on the 800x600 offscreen screen");
        auto w = open(false, "m");
        QTRY_VERIFY(w.view->model()->rowCount() >= 8);
        QTest::mouseMove(w.child->viewport(), plateOf(w, 0).center());
        QTRY_VERIFY(w.child->property("explorerHoverRow").toInt() == 1);
        const QPoint global = QCursor::pos();
        QVERIFY(explorerApplyViewMode(w.window->currentPage(), "details"));
        w.view = w.window->currentPage()->folderView();
        w.child = w.view->childView();
        QCOMPARE(QCursor::pos(), global);
        QTest::qWait(250);
        const int want = hoverUnderCursor(w);
        QVERIFY2(want > 0, "the old pointer position is over a row of the new layout");
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), want);
        // and back to an icon mode
        QVERIFY(explorerApplyViewMode(w.window->currentPage(), "l"));
        w.view = w.window->currentPage()->folderView();
        w.child = w.view->childView();
        QTest::qWait(250);
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), hoverUnderCursor(w));
    }
    void hoverFollowsAResize() {
        if(!realPointer()) QSKIP("real pointer events need DPR 1 on the 800x600 offscreen screen");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for(int i = 0; i < 60; ++i) QVERIFY(writeFile(dir.filePath(QStringLiteral("arquivo-%1.txt").arg(i, 2, 10, QLatin1Char('0'))), 3));
        auto w = open(false, "m", dir.path(), 700);
        QTRY_VERIFY(w.view->model()->rowCount() == 60);
        auto* list = qobject_cast<QListView*>(w.child);
        QVERIFY(list);
        int perLine = 1;   // cells on the first grid line
        while(perLine < 60 && list->visualRect(rowIdx(w, perLine)).top() == list->visualRect(rowIdx(w, 0)).top()) ++perLine;
        QVERIFY2(perLine >= 4 && perLine < 59, qPrintable(QString::number(perLine)));
        // third item of the SECOND grid line
        QModelIndex target = rowIdx(w, perLine + 2);
        QTest::mouseMove(w.child->viewport(), plateOf(w, perLine + 2).center());
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), target.row() + 1);
        const QPoint global = QCursor::pos();
        w.window->resize(420, 700);   // fewer cells per line: the grid reflows under the parked pointer
        QTest::qWait(250);
        QCOMPARE(QCursor::pos(), global);
        const int want = hoverUnderCursor(w);
        QVERIFY2(want != target.row() + 1, "the grid reflowed under the pointer");
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), want);
    }

    // ---- F-03: the infotip's words and units go through tr() --------------------------------------------------------------------------
    void infoTipIsTranslated() {
        QCoreApplication::removeTranslator(&translator_);
        QTranslator en;
        QVERIFY2(en.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)), "en .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&en));
        const QLocale previous = QLocale();
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        const qint64 m = QDateTime(QDate(2026, 11, 25), QTime(21, 26)).toSecsSinceEpoch();
        const QString png = fixture_.path() + QStringLiteral("/foto-azul.png");
        const QString doc = explorerInfoTipText(QStringLiteral("notas.txt"), false, 602, m, m, QString());
        const QString pic = explorerInfoTipText(QStringLiteral("foto-azul.png"), false, 5002, m, m, png);
        const QString dir = explorerInfoTipText(QStringLiteral("Alfa"), true, 0, m, m, fixture_.path() + QStringLiteral("/Alfa"));
        const QString med = explorerInfoTipText(QStringLiteral("musica.mp3"), false, 4096, m, m, QString());
        QLocale::setDefault(previous);
        QCoreApplication::removeTranslator(&en);
        QVERIFY(QCoreApplication::installTranslator(&translator_));
        QCOMPARE(doc, QStringLiteral("Type: Text Document\nSize: 602 bytes\nDate modified: 11/25/2026 9:26 PM"));
        QCOMPARE(pic, QStringLiteral("Item type: PNG File\nDimensions: 256 x 180\nSize: 4.88 KB"));
        QCOMPARE(dir, QStringLiteral("Date created: 11/25/2026 9:26 PM\nEmpty folder"));
        QCOMPARE(med, QStringLiteral("Item type: MP3 File\nSize: 4.00 KB"));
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
    HoverTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_hover.moc"
