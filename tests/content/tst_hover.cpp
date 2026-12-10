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
#include "explorerfoldersize.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/folderitemdelegate.h>
#include <QtTest>
#include <QRegularExpression>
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
#include <QTextDocument>
#include <QTextLayout>
#include <QTextOption>
#include <QToolTip>
#include <QLabel>
#include <QWheelEvent>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <ctime>
#include <malloc.h>
#include <atomic>
#include <thread>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "settings.h"
#include "explorersafetext.h"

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
            // (the type may be followed by the name of the machine's own default application: "Documento de Texto (Editor)", w49)
            static const QRegularExpression shape(QStringLiteral("^Tipo: Documento de Texto( \\([^\\n]+\\))?\nTamanho: 602 bytes\nData de modificação: "));
            QVERIFY2(shape.match(tip).hasMatch(), qPrintable(tip));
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

    // ---- p10 bench (manual: P10_PLATE_BENCH=1, pin with taskset): CPU of the plate geometry on repaint/hover with 2 000 selected items ------
    void benchPlates2000() {
        if(qEnvironmentVariableIsEmpty("P10_PLATE_BENCH")) QSKIP("manual bench");
        QStandardItemModel model;
        for(int i = 0; i < 2000; ++i)
            model.appendRow(new QStandardItem(QStringLiteral("Gravando 2026-12-09 0859%1 relatório final.mp4").arg(i, 2, 10, QLatin1Char('0'))));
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
        QImage img(list.viewport()->size(), QImage::Format_ARGB32_Premultiplied);
        const QRegion clip(list.viewport()->rect());
        { QPainter warm(&img); explorerPaintCellPlates(&list, &warm, clip); }
        const auto cpu = [] { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6; };
        double best = 1e9, bestHover = 1e9;
        for(int rep = 0; rep < 5; ++rep) {
            const double t0 = cpu();
            for(int i = 0; i < 50; ++i) { img.fill(Qt::white); QPainter p(&img); explorerPaintCellPlates(&list, &p, clip); }
            best = std::min(best, (cpu() - t0) / 50);
            const double t1 = cpu();
            for(int y = 0; y < 700; y += 2) for(int x = 0; x < 1100; x += 50) explorerHoverRowAt(&list, QPoint(x, y));
            bestHover = std::min(bestHover, cpu() - t1);
        }
        qInfo("P10BENCH repaint %.3f ms CPU (all visible plates), hover sweep 7700 points %.3f ms CPU", best, bestHover);
    }

#ifdef EXPLORER_TEST_HOOKS
    // ---- p10: the plate geometry is cached per (label text, layout context): a font change, a rename, a view-mode/icon-size change and an
    // item font (italic/bold) must give the plate a fresh layout gives, never the cached one of the old state. The CTest entries run this at
    // DPR 1, 1.5 and 2. The cache stays bounded with 50 000 different names.
    void plateCacheNeverServesAStaleLabel() {
        explorerPlateLabelCacheForTests(1);
        QStandardItemModel model;
        const QStringList names{QStringLiteral("a.txt"), QStringLiteral("Gravando 2026-12-09 085902.mp4"),
                                QStringLiteral("Relatorio anual de vendas por regiao 2026 final revisado.txt"),
                                QStringLiteral("SemEspacosNenhumNoNomeMuitoMuitoComprido0123456789.txt"), QStringLiteral("zzarquivogrande.txt")};
        const auto cellSize = [&](const QSize& size) {   // libfm's delegate answers the grid size as the item size; the plain one does not
            for(int r = 0; r < model.rowCount(); ++r) model.item(r)->setSizeHint(size);
        };
        for(const QString& n : names) model.appendRow(new QStandardItem(n));
        cellSize(QSize(116, 172));
        QListView list;
        list.setViewMode(QListView::IconMode);
        list.setResizeMode(QListView::Adjust);
        list.setUniformItemSizes(true);
        list.setIconSize(QSize(96, 96));
        list.setGridSize(QSize(116, 172));   // room for 3-4 label lines under the icon, like libfm's Extra large grid
        list.setMovement(QListView::Static);
        list.setModel(&model);
        list.resize(800, 600);
        list.show();
        QVERIFY(QTest::qWaitForWindowExposed(&list));
        const auto plates = [&] {
            QList<QRect> out;
            for(int r = 0; r < model.rowCount(); ++r) out << explorerCellPlateRect(&list, model.index(r, 0));
            return out;
        };
        const auto fresh = [&] {
            explorerPlateLabelCacheForTests(2);   // bypass: lay every label out again
            const QList<QRect> out = plates();
            explorerPlateLabelCacheForTests(3);
            return out;
        };
        QStringList problems;
        const auto check = [&](const char* step, bool mustChange, const QList<QRect>& before) {
            const QList<QRect> cached = plates(), again = plates(), want = fresh();   // `again` is served from the cache
            for(int r = 0; r < want.size(); ++r)
                if(cached.at(r) != want.at(r) || again.at(r) != want.at(r))
                    problems << QStringLiteral("%1: %2 cached %3,%4 %5x%6, laid out %7,%8 %9x%10").arg(QLatin1String(step), model.index(r, 0).data().toString())
                                    .arg(again.at(r).x()).arg(again.at(r).y()).arg(again.at(r).width()).arg(again.at(r).height())
                                    .arg(want.at(r).x()).arg(want.at(r).y()).arg(want.at(r).width()).arg(want.at(r).height());
            if(mustChange && want == before) problems << QStringLiteral("%1: the step changed no plate (the test proves nothing)").arg(QLatin1String(step));
            return want;
        };
        QList<QRect> state = check("start", false, {});
        QVERIFY(explorerPlateLabelCacheForTests(0) > 0);   // the plates above came from the cache
        // font of the view (Preferences > font, a DPI/theme change that changes the font)
        const QFont original = list.font();
        QFont big = original;
        if(big.pointSizeF() > 0) big.setPointSizeF(big.pointSizeF() * 1.6);
        else big.setPixelSize(big.pixelSize() * 8 / 5);
        list.setFont(big);
        state = check("view font", true, state);
        // rename
        model.item(1)->setText(QStringLiteral("x.mp4"));
        model.item(0)->setText(QStringLiteral("Um nome bem mais comprido que antes para quebrar em linhas.txt"));
        state = check("rename", true, state);
        // a font of the item only (the model's FontRole; libfm makes hidden files italic the same way)
        QFont bold = big;
        bold.setBold(true);
        if(bold.pointSizeF() > 0) bold.setPointSizeF(bold.pointSizeF() * 1.5);
        else bold.setPixelSize(bold.pixelSize() * 3 / 2);
        model.item(2)->setData(bold, Qt::FontRole);   // only one line of the long name fits under the icon now
        state = check("item font", true, state);
        // view mode / icon size: Medium icons (the label width and the room under the icon change)
        list.setIconSize(QSize(48, 48));
        list.setGridSize(QSize(88, 100));
        cellSize(QSize(88, 100));
        state = check("medium icons", true, state);
        // and back to the first font: the old context must not come back with entries of another state
        list.setFont(original);
        state = check("font back", true, state);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        // bounded: 50 000 different names never keep more than the cap, and the memory of a full cache is small
        explorerPlateLabelCacheForTests(1);
        QStandardItemModel many;
        for(int i = 0; i < 50000; ++i) many.appendRow(new QStandardItem(QStringLiteral("Relatório de vendas do trimestre número %1 versão final.txt").arg(i)));
        list.setModel(&many);
        QVERIFY(list.visualRect(many.index(many.rowCount() - 1, 0)).isValid());   // the view lays its 50 000 cells out before the heap is read
        explorerCellPlateRect(&list, many.index(0, 0));
        explorerPlateLabelCacheForTests(1);
        const size_t heap0 = mallinfo2().uordblks;
        for(int i = 0; i < 50000; ++i) explorerCellPlateRect(&list, many.index(i, 0));
        const int entries = explorerPlateLabelCacheForTests(0), cap = explorerPlateLabelCacheForTests(4);
        const qint64 grown = qint64(mallinfo2().uordblks) - qint64(heap0);
        qInfo("plate label cache: %d entries (cap %d) after 50 000 names, heap +%lld bytes", entries, cap, grown);
        QVERIFY2(entries <= cap && cap <= 4096, qPrintable(QStringLiteral("%1 entries, cap %2").arg(entries).arg(cap)));
        QVERIFY2(grown < 1024 * 1024, qPrintable(QStringLiteral("cache heap +%1 bytes").arg(grown)));
        explorerPlateLabelCacheForTests(1);
    }
#endif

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

    // ---- w17: the measured medium-icon plate (74 x 68 / 74 x 83), docs/fidelity/hover-states.md "Medidas da onda 17" ---------------------
    // the Windows fixture of .state/p8/w11-ref/4-hover-placa: pasta1..3 and arquivo01..30.txt (the label of "arquivoNN.txt" wraps in two lines)
    static bool makeMeasuredFixture(const QString& path) {
        QDir d(path);
        for(const char* n : {"pasta1", "pasta2", "pasta3"}) if(!d.mkdir(QString::fromUtf8(n))) return false;
        for(int i = 1; i <= 30; ++i) if(!writeFile(d.filePath(QStringLiteral("arquivo%1.txt").arg(i, 2, 10, QLatin1Char('0'))), 3)) return false;
        return writeFile(d.filePath(QStringLiteral("zzarquivogrande.txt")), 3);   // wraps in two label lines in the 88 px cell
    }
    void mediumPlateIsTheMeasuredSize_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void mediumPlateIsTheMeasuredSize() {
        QFETCH(bool, dark);
        QTemporaryDir dir;
        QVERIFY(dir.isValid() && makeMeasuredFixture(dir.path()));
        auto w = open(dark, "m", dir.path());
        auto* list = qobject_cast<QListView*>(w.child);
        QVERIFY(list);
        QTRY_VERIFY(w.view->model()->rowCount() == 34);
        const ExplorerContentTokens t = explorerContentTokens(dark);
        // Windows: 74 x 68 with a one-line label, 74 x 83 with two. The width is applied; the height is the one that covers libfm's label,
        // which sits 3-4 px lower than Explorer's (Windows height + 3 / + 4: 71 / 87), see hover-states.md
        // p10: a label line wider than 74 px (libfm wraps at its cell width; 'zzarquivogrande.txt' is one 75 px word) widens the plate to the
        // label's selection rectangle, so that the plate covers all of the text (owner's rule; plateCoversTheWholeLabel checks the pixels)
        const struct { int row; int h; bool wide; } cases[] = {{1, 71, false}, {3, 71, false}, {33, 87, true}};
        for(const auto& c : cases) {
            const QModelIndex idx = rowIdx(w, c.row);
            const QRect plate = explorerCellPlateRect(list, idx);
            QVERIFY2((c.wide ? (plate.width() > 74 && plate.width() <= 80) : plate.width() == 74) && plate.height() == c.h,
                     qPrintable(QStringLiteral("%1: plate %2 x %3, want 74 x %4").arg(idx.data().toString()).arg(plate.width()).arg(plate.height()).arg(c.h)));
            const QRect cell = list->visualRect(idx);
            QVERIFY2(plate.left() >= cell.left() && plate.right() <= cell.right() && plate.top() >= cell.top() && plate.bottom() <= cell.bottom(), "inside the cell");
            hoverRow(w, c.row, plate.center());
            const QImage img = grabUntil(w.child->viewport(), plate.center() - QPoint(0, 10), t.hover);
            // the lit pixels are exactly the plate: the first / last row and column inside, one pixel outside is the background
            QCOMPARE(hex(at(img, QPoint(plate.center().x(), plate.top() + 1))), hex(t.hover));
            QCOMPARE(hex(at(img, QPoint(plate.center().x(), plate.bottom() - 1))), hex(t.hover));
            QCOMPARE(hex(at(img, QPoint(plate.left() + 1, plate.center().y()))), hex(t.hover));
            QCOMPARE(hex(at(img, QPoint(plate.right() - 1, plate.center().y()))), hex(t.hover));
            QCOMPARE(hex(at(img, QPoint(plate.center().x(), plate.bottom() + 1))), hex(t.background));
            QCOMPARE(hex(at(img, QPoint(plate.left() - 1, plate.center().y()))), hex(t.background));
            QCOMPARE(hex(at(img, QPoint(plate.right() + 1, plate.center().y()))), hex(t.background));
            // the label's ink stays inside the plate (the plate is not shorter than the text it lights)
            const QImage plain = [&] { away(w); return grabSettled(w.child->viewport()); }();
            const QRect below(plate.left(), plate.bottom() + 1, plate.width(), 4);
            for(int y = below.top(); y <= below.bottom(); ++y)
                for(int x = below.left(); x <= below.right(); x += 3)
                    QVERIFY2(at(plain, QPoint(x, y)) == t.background, qPrintable(QStringLiteral("ink below the plate of %1 at %2,%3").arg(idx.data().toString()).arg(x).arg(y)));
        }
    }

    // ---- p10: the plate covers ALL the text the delegate draws (owner report: a 3-line 'Gravando 2026-12-09 085902.mp4' ran below the
    // selection). Pixels: the ink box of the label (grabbed at rest) lies inside the painted plate (hover and selection), every icon mode,
    // light/dark, with and without thumbnails, names of 1..4 lines; the CTest entries add DPR 1.5 / 2.
    void plateCoversTheWholeLabel_data() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<bool>("thumbs");
        for(const char* m : {"xl", "l", "m"})
            for(const bool dark : {false, true})
                for(const bool thumbs : {true, false})
                    QTest::addRow("%s-%s-%s", m, dark ? "dark" : "light", thumbs ? "thumbs" : "icons") << QString::fromLatin1(m) << dark << thumbs;
    }
    void plateCoversTheWholeLabel() {
        QFETCH(QString, mode);
        QFETCH(bool, dark);
        QFETCH(bool, thumbs);
        auto& settings = static_cast<Application*>(qApp)->settings();
        const bool oldThumbs = settings.showThumbnails();
        settings.setShowThumbnails(thumbs);
        const auto restore = qScopeGuard([&] { settings.setShowThumbnails(oldThumbs); });
        QTemporaryDir dir(QDir::tempPath() + QStringLiteral("/pl-XXXXXX"));
        QVERIFY(dir.isValid());
        const QStringList names{QStringLiteral("a.txt"), QStringLiteral("Gravando 2026-12-09 085902.mp4"),
                                QStringLiteral("Relatorio anual de vendas por regiao 2026 final revisado.txt"),
                                QStringLiteral("gjpqy gjpqy gjpqy gjpqy gjpqy gjpqy gjpqy gjpqy.txt"),
                                QStringLiteral("SemEspacosNenhumNoNomeMuitoMuitoComprido0123456789.txt"),
                                QStringLiteral("foto de um passeio longo gjpqy.png")};
        for(const QString& n : names) {
            if(n.endsWith(QLatin1String(".png"))) {
                QImage img(240, 160, QImage::Format_RGB32);
                img.fill(QColor(30, 120, 200));
                QVERIFY(img.save(dir.filePath(n)));
            }
            else QVERIFY(writeFile(dir.filePath(n), 10));
        }
        auto w = open(dark, mode.toLatin1().constData(), dir.path(), 1000);
        auto* list = qobject_cast<QListView*>(w.child);
        QVERIFY(list && list->viewMode() == QListView::IconMode);
        QTRY_COMPARE(w.view->model()->rowCount(), names.size());
        QTest::qWait(thumbs ? 600 : 100);   // thumbnails load lazily
        const ExplorerContentTokens t = explorerContentTokens(dark);
        const QSize margins = dynamic_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(0))->getMargins();
        away(w);
        list->clearSelection();
        const QImage plain = grabSettled(list->viewport());
        const double r = plain.devicePixelRatio();
        const QRect vpDev(QPoint(0, 0), plain.size());
        const auto devRect = [r](const QRect& l) {
            return QRect(QPoint(int(std::floor(l.left() * r)), int(std::floor(l.top() * r))), QPoint(int(std::ceil((l.right() + 1) * r)) - 1, int(std::ceil((l.bottom() + 1) * r)) - 1));
        };
        const auto diff = [](const QColor& a, const QColor& b) { return std::max({qAbs(a.red() - b.red()), qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue())}); };
        QStringList problems;
        int checked = 0;
        for(int row = 0; row < w.view->model()->rowCount(); ++row) {
            const QModelIndex idx = w.view->model()->index(row, 0);
            const QString name = idx.data().toString();
            const QRect cell = list->visualRect(idx);
            if(!list->viewport()->rect().contains(cell)) continue;   // only whole cells
            // the label's ink at rest: everything below the icon box that is not the background
            const QRect labelArea = devRect(QRect(QPoint(cell.left(), cell.top() + margins.height() + list->iconSize().height() + 1), cell.bottomRight())).intersected(vpDev);
            QRect ink;
            for(int y = labelArea.top(); y <= labelArea.bottom(); ++y)
                for(int x = labelArea.left(); x <= labelArea.right(); ++x)
                    if(diff(plain.pixelColor(x, y), t.background) > 8) ink |= QRect(x, y, 1, 1);
            if(ink.isEmpty()) { problems << QStringLiteral("%1: no label ink").arg(name); continue; }
            const QRect search = devRect(cell.adjusted(-4, -4, 4, 4)).intersected(vpDev);
            const auto plateOfFill = [&](const QImage& img, const QList<QColor>& fills) {
                QRect box;
                for(int y = search.top(); y <= search.bottom(); ++y)
                    for(int x = search.left(); x <= search.right(); ++x)
                        for(const QColor& f : fills)
                            if(diff(img.pixelColor(x, y), f) <= 2) { box |= QRect(x, y, 1, 1); break; }
                return box;
            };
            // hover
            hoverRow(w, row, plateOf(w, row).center());
            w.child->setProperty("explorerHoverRow", row + 1);   // the same state the pointer sets, also where offscreen drops the pointer
            w.child->viewport()->update();
            const QImage hov = grabSettled(list->viewport());
            // selection (current or not, active or not: one of the selection fills)
            away(w);
            w.child->setProperty("explorerHoverRow", 0);
            list->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect);
            const QImage sel = grabSettled(list->viewport());
            list->clearSelection();
            for(const auto& [what, img, fills] : {std::make_tuple(QStringLiteral("hover"), hov, QList<QColor>{t.hover}),
                                                  std::make_tuple(QStringLiteral("selection"), sel, QList<QColor>{t.selectedActive, t.selectedNonCurrent, t.selectedInactive})}) {
                const QRect plate = plateOfFill(img, fills);
                if(plate.isEmpty()) { problems << QStringLiteral("%1 %2: no plate painted").arg(name, what); continue; }
                if(!plate.adjusted(-1, -1, 1, 1).contains(ink))   // the 1 px border around the fill belongs to the plate
                    problems << QStringLiteral("%1 %2: ink %3,%4..%5,%6 outside plate %7,%8..%9,%10 (device px)").arg(name, what)
                                    .arg(ink.left()).arg(ink.top()).arg(ink.right()).arg(ink.bottom())
                                    .arg(plate.left()).arg(plate.top()).arg(plate.right()).arg(plate.bottom());
            }
            ++checked;
        }
        QVERIFY2(checked >= 5, qPrintable(QStringLiteral("only %1 whole cells").arg(checked)));
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // ---- w17: a folder's infotip lists its contents (measured: creation date, size, up to 3 folders, up to 3 files ending in "...") --------
    void infoTipListsTheFolderContents() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const qint64 m = QDateTime(QDate(2026, 11, 26), QTime(20, 42)).toSecsSinceEpoch();
        const QString date = QStringLiteral("26/11/2026 20:42");
        const QString full = dir.filePath(QStringLiteral("pasta-cheia"));
        QVERIFY(QDir().mkpath(full + QStringLiteral("/alfa")));
        QVERIFY(QDir().mkpath(full + QStringLiteral("/beta")));
        QVERIFY(QDir().mkpath(full + QStringLiteral("/gama")));
        for(int i : {10, 2, 1, 3}) QVERIFY(writeFile(full + QStringLiteral("/arquivo%1.txt").arg(i), 1000));
        QVERIFY(writeFile(full + QStringLiteral("/alfa/dentro.bin"), 14000));   // the size is the whole tree
        QVERIFY(writeFile(full + QStringLiteral("/.oculto"), 5));                // hidden: counted in the size, never listed
        const quint64 total = 4 * 1000 + 14000 + 5;
        const QLocale pt(QLocale::Portuguese, QLocale::Brazil);
        // p11: the size line is not part of the item's tip text: explorerShowItemTip adds it while ExplorerFolderSize counts (tests/foldersize)
        (void)total;
        (void)pt;
        const QString want = QStringLiteral("Data da criação: ") + date
                           + QStringLiteral("\nPastas: alfa, beta, gama\nArquivos: arquivo1.txt, arquivo2.txt, arquivo3.txt, ...");   // natural order: 2 before 10
        QString got;
        for(int i = 0; i < 20 && got != want; ++i) got = explorerInfoTipText(QStringLiteral("pasta-cheia"), true, 0, m, m, full);
        QCOMPARE(got, want);
        // exactly three names of a kind: no ellipsis; one kind only: no line for the other
        const QString few = dir.filePath(QStringLiteral("poucos"));
        QVERIFY(QDir().mkpath(few + QStringLiteral("/b")));
        QVERIFY(QDir().mkpath(few + QStringLiteral("/a")));
        QVERIFY(QDir().mkpath(few + QStringLiteral("/c")));
        QString gotFew;
        const QString wantFew = QStringLiteral("Data da criação: ") + date + QStringLiteral("\nPastas: a, b, c");
        for(int i = 0; i < 20 && gotFew != wantFew; ++i) gotFew = explorerInfoTipText(QStringLiteral("poucos"), true, 0, m, m, few);
        QCOMPARE(gotFew, wantFew);
        QVERIFY(QDir().mkpath(few + QStringLiteral("/d")));
        QString gotMore;
        for(int i = 0; i < 20 && !gotMore.contains(QStringLiteral("a, b, c, ...")); ++i) gotMore = explorerInfoTipText(QStringLiteral("poucos"), true, 0, m, m, few);
        QVERIFY2(gotMore.endsWith(QStringLiteral("Pastas: a, b, c, ...")), qPrintable(gotMore));
        // a link to a folder is not followed for the size (a loop would never end)
        QVERIFY(QFile::link(full, few + QStringLiteral("/laco")));
        QString gotLink;
        for(int i = 0; i < 20 && !gotLink.contains(QStringLiteral("Pastas:")); ++i) gotLink = explorerInfoTipText(QStringLiteral("poucos"), true, 0, m, m, few);
        QVERIFY2(gotLink.contains(QStringLiteral("Pastas: ")) && !gotLink.contains(QStringLiteral("Tamanho: ")), qPrintable(gotLink));
    }

    // H1 (w17 review): the names the tip lists are attacker-controlled: a line break forges rows, a bidi control reorders them, "<b>x" stays text
    void infoTipNamesAreSafeTextOneRowEach() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const qint64 m = QDateTime(QDate(2026, 11, 26), QTime(20, 42)).toSecsSinceEpoch();
        const QString hostile = dir.filePath(QStringLiteral("hostil"));
        const QString rlo = QString(QChar(0x202E)), lri = QString(QChar(0x2066));
        QVERIFY(QDir().mkpath(hostile + QStringLiteral("/<b>x&amp;")));                                                  // a name cannot hold "/" ("<b>x</b>"): "<b>x&amp;" is as much HTML
        QVERIFY(QDir().mkpath(hostile + QStringLiteral("/") + rlo + QStringLiteral("gpj.pasta")));
        QVERIFY(writeFile(hostile + QStringLiteral("/falso\nTamanho: 0 bytes\nArquivos: nenhum"), 3));
        QVERIFY(writeFile(hostile + QStringLiteral("/") + lri + QStringLiteral("ab.txt"), 3));
        QString got;
        for(int i = 0; i < 20 && !got.contains(QStringLiteral("Arquivos:")); ++i) got = explorerInfoTipText(QStringLiteral("hostil"), true, 0, m, m, hostile);
        const QStringList rows = got.split(QLatin1Char('\n'));
        QVERIFY2(rows.size() == 3, qPrintable(got));                                            // creation date, folders, files: nothing forged
        QVERIFY2(rows[0].startsWith(QStringLiteral("Data da criação: ")), qPrintable(got));     // (the size line is added when the tip shows: p11)
        QVERIFY2(rows[1].startsWith(QStringLiteral("Pastas: ")) && rows[2].startsWith(QStringLiteral("Arquivos: ")), qPrintable(got));
        QVERIFY2(rows[1].contains(QStringLiteral("<b>x")), qPrintable(got));                   // the tag characters are kept as text (the HTML layer escapes them)
        for(const QChar c : got) {
            const ushort u = c.unicode();
            QVERIFY2(!((u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069) || u == 0x200E || u == 0x200F), qPrintable(got));
        }
        QVERIFY2(rows[2].contains(QStringLiteral("falso") ) && rows[2].contains(QChar(0xFFFD)), qPrintable(rows[2]));   // the \n of the name became U+FFFD, on the same row
        QVERIFY2(!got.contains(QStringLiteral("\nTamanho: 0 bytes\nArquivos: nenhum")), qPrintable(got));
    }

    // ---- w17: the item infotip box (Windows 11, .state/p8/w11-ref/2-tooltips) ---------------------------------------------------------
    static QWidget* visibleTip() {
        for(QWidget* t : QApplication::topLevelWidgets()) if(t->isVisible() && t->inherits("QTipLabel")) return t;
        return nullptr;
    }
    // the real help event over the item named `name`; returns the grabbed tip label (null image when none appeared)
    QImage itemTip(Win& w, const QString& name, QPoint* globalPos = nullptr, QRect* tipRect = nullptr) {
        QToolTip::hideText();
        int row = -1;
        for(int r = 0; r < w.view->model()->rowCount(); ++r) if(rowIdx(w, r).data().toString() == name) row = r;
        if(row < 0) return QImage();
        const QPoint pos = plateOf(w, row).center();
        const QPoint global = w.child->viewport()->mapToGlobal(pos);
        if(globalPos) *globalPos = global;
        QHelpEvent ev(QEvent::ToolTip, pos, global);
        for(int i = 0; i < 20; ++i) {   // the folder tip asks the file system through a bounded worker: a loaded machine may need a second go
            QApplication::sendEvent(w.child->viewport(), &ev);
            QTest::qWait(30);
            if(QWidget* tip = visibleTip()) {
                if(i < 3 && name.startsWith(QLatin1String("pasta")) && !tip->isVisible()) continue;
                if(tipRect) *tipRect = QRect(tip->pos(), tip->size());
                if(qEnvironmentVariableIsSet("W17H_DEBUG")) { const QFontMetrics fm(tip->font()); qInfo() << "TIP" << tip->font().family() << tip->font().pointSizeF() << tip->font().pixelSize() << "lineSpacing" << fm.lineSpacing() << "height" << fm.height() << "leading" << fm.leading() << "widest" << [&] { int m = 0; for(const QString& l : static_cast<QLabel*>(tip)->text().split(QLatin1Char('\n'))) m = qMax(m, fm.horizontalAdvance(l)); return m; }() << "margin" << static_cast<QLabel*>(tip)->margin() << tip->contentsMargins() << tip->size() << tip->styleSheet(); }
                return tip->grab().toImage();
            }
        }
        return QImage();
    }
    // the tip is a text box: its size is that of the text (a QLabel) plus the frame; the Windows box is 15 px per line + 5 high and the
    // widest line + 14 wide (inked text starts 6-7 px from the left border and ends ~7 px from the right one)
    void itemTipBoxIsTheMeasuredOne_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void itemTipBoxIsTheMeasuredOne() {
        QFETCH(bool, dark);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(writeFile(dir.filePath(QStringLiteral("texto.txt")), 11));
        QVERIFY(writeFile(dir.filePath(QStringLiteral("grande.bin")), 5 * 1024 * 1024));
        QVERIFY(QDir().mkdir(dir.filePath(QStringLiteral("pasta-vazia"))));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("pasta-cheia/alfa"))));
        QVERIFY(writeFile(dir.filePath(QStringLiteral("pasta-cheia/a.txt")), 3));
        QImage pic(640, 480, QImage::Format_RGB32);
        pic.fill(Qt::blue);
        QVERIFY(pic.save(dir.filePath(QStringLiteral("imagem.png"))));
        auto w = open(dark, "details", dir.path());
        QTRY_VERIFY(w.view->model()->rowCount() == 5);
        const QColor bg = dark ? QColor("#2b2b2b") : QColor("#f9f9f9"), border = dark ? QColor("#767676") : QColor("#e5e5e5"), ink = dark ? QColor("#ffffff") : QColor("#575757");
        for(const QString name : {QStringLiteral("texto.txt"), QStringLiteral("pasta-vazia"), QStringLiteral("pasta-cheia"), QStringLiteral("imagem.png")}) {
            QRect rect;
            QPoint global;
            const QImage img = itemTip(w, name, &global, &rect);
            QVERIFY2(!img.isNull(), qPrintable(name + QStringLiteral(": no tip")));
            int tipRow = -1;
            for(int r = 0; r < w.view->model()->rowCount(); ++r) if(rowIdx(w, r).data().toString() == name) tipRow = r;
            const QString tip = rowIdx(w, tipRow).data(Qt::ToolTipRole).toString();
            const int lines = tip.count(QLatin1Char('\n')) + 1 + (name == QLatin1String("pasta-cheia") ? 1 : 0);   // p11: + the size line
            const double dpr = img.devicePixelRatio();
            const QSize logical(int(std::lround(img.width() / dpr)), int(std::lround(img.height() / dpr)));
            QVERIFY2(logical.height() == 15 * lines + 5, qPrintable(QStringLiteral("%1: %2 lines, box %3 x %4, measured height %5").arg(name).arg(lines).arg(logical.width()).arg(logical.height()).arg(15 * lines + 5)));
            QCOMPARE(hex(at(img, QPoint(logical.width() / 2, 0))), hex(border));                       // the 1 px border: top, bottom, left, right
            QCOMPARE(hex(at(img, QPoint(logical.width() / 2, logical.height() - 1))), hex(border));
            QCOMPARE(hex(at(img, QPoint(0, logical.height() / 2))), hex(border));
            QCOMPARE(hex(at(img, QPoint(logical.width() - 1, logical.height() / 2))), hex(border));
            QCOMPARE(hex(at(img, QPoint(1, logical.height() / 2))), hex(bg));
            QCOMPARE(hex(at(img, QPoint(logical.width() - 2, logical.height() / 2))), hex(bg));
            // ink: the text colour is the measured one and starts 6-7 px from the left border
            int firstInkX = -1;
            bool inkColor = false;
            for(int x = 2; x < logical.width() - 2 && firstInkX < 0; ++x)
                for(int y = 2; y < logical.height() - 2; ++y) {
                    const QColor c = at(img, QPoint(x, y));
                    if(c != bg) { firstInkX = x; break; }
                }
            for(int y = 2; y < logical.height() - 2 && !inkColor; ++y)
                for(int x = 2; x < logical.width() - 2; ++x) if(at(img, QPoint(x, y)) == ink) { inkColor = true; break; }
            QVERIFY2(inkColor, qPrintable(QStringLiteral("%1: no pixel of the measured ink %2").arg(name, hex(ink))));
            // (a fractional DPR hints the first stem one logical pixel later)
            QVERIFY2(firstInkX >= 6 && firstInkX <= (dpr == 1.0 ? 8 : 9), qPrintable(QStringLiteral("%1: ink starts %2 px from the border, measured 6-7").arg(name).arg(firstInkX)));
            // Windows: the box's top-left corner is the pointer + (0, 18)
            // (a pointer near the screen edge gets a moved box: at 1.5x / 2x the 800x600 device-pixel offscreen screen holds only part of the window)
            if(QGuiApplication::primaryScreen()->availableGeometry().contains(QRect(global + QPoint(0, 18), rect.size()))) QCOMPARE(rect.topLeft(), global + QPoint(0, 18));
        }
    }

    void noItemTooltipSettingSuppressesTheTip() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setNoItemTooltip(true);
        auto w = open(false, "details");
        QTRY_VERIFY(w.view->model()->rowCount() >= 8);
        const QImage tip = itemTip(w, QStringLiteral("notas.txt"));
        settings.setNoItemTooltip(false);
        QVERIFY2(tip.isNull(), "Preferences > no item tooltip: no tip");
        QToolTip::hideText();
        auto w2 = open(false, "details");
        QTRY_VERIFY(w2.view->model()->rowCount() >= 8);
        QVERIFY(!itemTip(w2, QStringLiteral("notas.txt")).isNull());   // and back on
    }

    // ---- w61: the item tip starts with the COMPLETE name when the label is cut (docs/fidelity/icon-label-expand.md) ----------------
    // Explorer (reference VM) does not grow the label of a selected/hovered item; it puts the whole name, wrapped, in the tip.
    static QStringList longNames() {
        const QString cjkUnit = QString::fromUtf8("日本語のとても長いファイル名を表示するテストですこれは切り捨てられるはずです");   // 36 characters, 3 bytes each
        const QString cjk = cjkUnit + cjkUnit + QString::fromUtf8("日本語のとても") + QStringLiteral(".txt");   // 79 characters + 4, 241 bytes: a name is at most 255 bytes
        const QString arabicUnit = QString::fromUtf8("اسم ملف طويل جدا لاختبار عرض الاسم الكامل عندما يكون الملصق مقطوعا ");   // 2 bytes per letter
        const QString arabic = arabicUnit + arabicUnit + QStringLiteral(".txt");
        QString emoji;
        for(int i = 0; i < 9; ++i) emoji += QString::fromUtf8("📁 relatório ");   // 4 + 1 + 10 bytes each
        return {
            QStringLiteral("Relatorio anual de vendas regionais do exercicio fiscal de dois mil e vinte e seis versao final revisada com mais algumas palavras para passar de quatro linhas em qualquer modo.txt"),
            QStringLiteral("Relatorio_anual_de_vendas_regionais_do_exercicio_fiscal_2026_versao_final_revisada_sem_nenhum_espaco_e_com_muitos_caracteres_para_passar_de_qualquer_celula_de_qualquer_modo.txt"),
            QStringLiteral("sem extensao mas com um nome muito longo para caber na celula do modo de icones e ainda mais palavras para garantir que o corte aconteca em todos os modos de exibicao disponiveis"),
            QStringLiteral("abc.extensaomuitolongaextensaomuitolongaextensaomuitolongaextensaomuitolongaextensaomuitolongaextensaomuitolongaextensaomuitolongaextensaomuitolongaextensaomuitolonga"),
            cjk, arabic, emoji.trimmed(),
            QStringLiteral("falso\nTamanho: 0 bytes\n") + QStringLiteral("nome muito longo com quebra de linha dentro dele para testar texto seguro no tip do item cortado pela celula do modo de icones grandes"),
        };
    }
    QString makeLongFolder(const QString& dir) {
        QDir d(dir);
        const QString folder = QStringLiteral("pasta com nome muito longo para testar como o Explorador corta o nome de pastas e mais algumas palavras para garantir o corte em qualquer modo");
        if(!d.mkpath(folder)) return QString();
        return folder;
    }
    static QStringList tipPlainLines(QWidget* tip) {
        auto* label = qobject_cast<QLabel*>(tip);
        if(!label) return {};
        QTextDocument doc;
        doc.setHtml(label->text());
        return doc.toPlainText().split(QLatin1Char('\n'));
    }
    // The real help event over the plate of `row`; the lines of the tip that appeared (empty list = none) and its box
    QStringList tipLinesOf(Win& w, int row, QSize* box = nullptr) {
        QToolTip::hideText();
        QPoint pos = plateOf(w, row).center();
        if(auto* tree = qobject_cast<QTreeView*>(w.child)) pos.setX(tree->header()->sectionViewportPosition(Fm::FolderModel::ColumnFileName) + 40);   // the Name cell
        QHelpEvent ev(QEvent::ToolTip, pos, w.child->viewport()->mapToGlobal(pos));
        for(int i = 0; i < 20; ++i) {
            QApplication::sendEvent(w.child->viewport(), &ev);
            QTest::qWait(30);
            if(QWidget* tip = visibleTip()) { if(box) *box = tip->size(); return tipPlainLines(tip); }
        }
        return {};
    }
    int rowNamed(const Win& w, const QString& name) const {
        for(int r = 0; r < w.view->model()->rowCount(); ++r) if(rowIdx(w, r).data().toString() == name) return r;
        return -1;
    }
    // Lines of text really painted in the label area of a cell (bands of rows that differ from the background), from the grab
    int drawnLabelLines(Win& w, int row) {
        auto* list = qobject_cast<QListView*>(w.child);
        const QImage img = grabSettled(w.child->viewport());
        const double dpr = img.devicePixelRatio();
        const QRect plate = plateOf(w, row);
        const int top = plate.top() + 3 + list->iconSize().height() + 1;
        const QColor bg = at(img, QPoint(plate.left() - 1 > 0 ? plate.left() - 1 : plate.left(), plate.bottom() + 2));
        int bands = 0;
        bool inBand = false;
        for(int dy = int(std::floor(top * dpr)); dy < int(std::ceil((plate.bottom() + 1) * dpr)) && dy < img.height(); ++dy) {
            bool ink = false;
            for(int dx = int(std::floor(plate.left() * dpr)); dx < int(std::ceil((plate.right() + 1) * dpr)) && dx < img.width(); ++dx)
                if(!sameColor(img.pixelColor(dx, dy), bg, 60)) { ink = true; break; }
            if(ink && !inBand) ++bands;
            inBand = ink;
        }
        return bands;
    }

    void tipStartsWithTheWholeNameWhenTheLabelIsCut_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("mode");
        for(const bool dark : {false, true})
            for(const char* m : {"xl", "l", "m", "details"})   // (compact modes: libfm sizes each item to its own text, no ellipsis ever, so no tip line)
                QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(QLatin1String(dark ? "dark" : "light"), QLatin1String(m)))) << dark << QString::fromLatin1(m);
    }
    void tipStartsWithTheWholeNameWhenTheLabelIsCut() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QStringList cut = longNames();
        for(const QString& n : cut) QVERIFY2(writeFile(dir.filePath(n), 3), qPrintable(n));
        const QString folder = makeLongFolder(dir.path());
        QVERIFY(!folder.isEmpty());
        cut << folder;
        const QStringList fits = {QStringLiteral("a.txt"), QStringLiteral("curto.txt"), QStringLiteral("Alfa")};
        QVERIFY(writeFile(dir.filePath(fits[0]), 3));
        QVERIFY(writeFile(dir.filePath(fits[1]), 3));
        QVERIFY(QDir(dir.path()).mkpath(fits[2]));
        auto w = open(dark, mode.toLatin1().constData(), dir.path());
        QTRY_VERIFY(w.view->model()->rowCount() == cut.size() + fits.size());
        const QFont tipFont = QToolTip::font();
        const QFontMetrics fm(tipFont);
        int withName = 0;
        for(const QString& name : cut) {
            const int row = rowNamed(w, name);
            QVERIFY2(row >= 0, qPrintable(name));
            QSize box;
            const QStringList lines = tipLinesOf(w, row, &box);
            QVERIFY2(!lines.isEmpty(), qPrintable(mode + QStringLiteral(": no tip for ") + name));
            const QString info = rowIdx(w, row).data(Qt::ToolTipRole).toString();
            const QStringList infoLines = info.split(QLatin1Char('\n'));
            // an Extra large cell can hold the whole of a short CJK / Arabic name: then nothing is cut and nothing is added
            if(lines.size() == infoLines.size()) { QVERIFY2(mode == QLatin1String("xl") && fm.horizontalAdvance(name) < 3 * 256, qPrintable(mode + QStringLiteral(": cut label but no name line: ") + name)); QCOMPARE(lines, infoLines); QToolTip::hideText(); continue; }
            ++withName;
            QVERIFY2(lines.size() > infoLines.size(), qPrintable(mode + QStringLiteral(": cut label but no name line: ") + lines.join(QLatin1Char('|'))));
            QVERIFY(lines[0] != infoLines[0]);
            const QString expected = explorerSafeText(name);
            const int nameCount = explorerWrapTipName(expected, tipFont, 399).size();
            const QStringList nameLines = lines.mid(0, nameCount);
            // the usual lines follow (a very long one, like a long extension in "Tipo:", wraps too: compare the text, not the line count)
            QCOMPARE(lines.mid(nameCount).join(QLatin1Char(' ')).remove(QLatin1Char(' ')), infoLines.join(QLatin1Char(' ')).remove(QLatin1Char(' ')));
            // the complete name, in order (the blank at a wrap point is dropped; a newline of the name became U+FFFD on the same line)
            QString joined;
            for(const QString& l : nameLines) joined += l;
            QCOMPARE(joined.remove(QLatin1Char(' ')), QString(expected).remove(QLatin1Char(' ')));
            for(const QString& l : nameLines)
                QVERIFY2(fm.horizontalAdvance(l) <= 399 + 1, qPrintable(QStringLiteral("a name line of %1 px: ").arg(fm.horizontalAdvance(l)) + l));
            // Explorer's box: 15 px per line + 5, at most 413 px wide
            QCOMPARE(box.height(), 15 * lines.size() + 5);
            QVERIFY2(box.width() <= 413 + 2, qPrintable(QStringLiteral("box %1 px for ").arg(box.width()) + lines.join(QLatin1Char('|'))));
            QToolTip::hideText();
        }
        QVERIFY2(withName >= cut.size() - 2, qPrintable(QStringLiteral("%1 of %2 cut names got the name line").arg(withName).arg(cut.size())));
        for(const QString& name : fits) {
            const int row = rowNamed(w, name);
            QVERIFY2(row >= 0, qPrintable(name));
            const QStringList lines = tipLinesOf(w, row);
            QVERIFY2(!lines.isEmpty(), qPrintable(name));
            QCOMPARE(lines.join(QLatin1Char('\n')), rowIdx(w, row).data(Qt::ToolTipRole).toString());   // nothing added when the name is whole
            QToolTip::hideText();
        }
    }

    // The decision follows what is DRAWN: the label has an ellipsis exactly when a line of the text was left out of the lines painted
    void cutDecisionMatchesTheDrawnLabel_data() {
        QTest::addColumn<QString>("mode");
        for(const char* m : {"xl", "l", "m"}) QTest::newRow(m) << QString::fromLatin1(m);
    }
    void cutDecisionMatchesTheDrawnLabel() {
        QFETCH(QString, mode);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QStringList names;
        // names that grow word by word, so that some of them end exactly on the last line that fits and the next one spills over
        // letters without ascenders or descenders only: the lines of text never touch, so the bands of ink are the lines
        QString name;
        const QString letters = QStringLiteral("aeonmursxczvw");
        for(int i = 0; i < 28; ++i) { name += QString(6, letters[i % letters.size()]) + QLatin1Char(' '); names << name.trimmed(); }
        for(int i = 10; i <= 240; i += 10) names << QString(i, QLatin1Char('x'));   // one token: breaks anywhere
        for(const QString& n : names) QVERIFY2(writeFile(dir.filePath(n), 1), qPrintable(n));
        auto w = open(false, mode.toLatin1().constData(), dir.path());
        QTRY_VERIFY(w.view->model()->rowCount() == names.size());
        auto* list = qobject_cast<QListView*>(w.child);
        QVERIFY(list);
        away(w);
        int cutCount = 0, wholeCount = 0, checked = 0;
        for(const QString& n : names) {
            const int row = rowNamed(w, n);
            QVERIFY(row >= 0);
            list->scrollTo(rowIdx(w, row));
            QTest::qWait(20);
            const QRect cell = list->visualRect(rowIdx(w, row));
            if(!list->viewport()->rect().contains(cell)) continue;
            const int drawn = drawnLabelLines(w, row);
            // the lines the text takes at the width of the label (the same Qt line breaking libfm's delegate uses, counted without any height limit)
            QTextLayout all(n, list->font());
            QTextOption wrap;
            wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            all.setTextOption(wrap);
            int needed = 0;
            all.beginLayout();
            for(;;) { QTextLine ln = all.createLine(); if(!ln.isValid()) break; ln.setLineWidth(cell.width() - 2 * 3 - 4); ++needed; }
            all.endLayout();
            const bool drawnCut = needed > drawn;
            QVERIFY2(explorerLabelIsCut(list, rowIdx(w, row)) == drawnCut,
                     qPrintable(QStringLiteral("%1 %2: %3 lines needed, %4 drawn, explorerLabelIsCut=%5").arg(mode, n).arg(needed).arg(drawn).arg(explorerLabelIsCut(list, rowIdx(w, row)))));
            ++checked;
            (drawnCut ? cutCount : wholeCount)++;
        }
        QVERIFY2(checked >= 10 && cutCount >= 3 && wholeCount >= 3, qPrintable(QStringLiteral("checked %1, cut %2, whole %3").arg(checked).arg(cutCount).arg(wholeCount)));
    }

    // Details: the name line belongs to the Name cell (Windows was not measured over the other columns: the tip of the row stays as it was)
    void detailsTipOverAnotherColumnKeepsTheUsualLines() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString name = QStringLiteral("Relatorio anual de vendas regionais do exercicio fiscal de dois mil e vinte e seis versao final revisada com mais algumas palavras.txt");
        QVERIFY(writeFile(dir.filePath(name), 3));
        auto w = open(false, "details", dir.path());
        QTRY_VERIFY(w.view->model()->rowCount() == 1);
        auto* tree = qobject_cast<QTreeView*>(w.child);
        QVERIFY(tree);
        const QString info = rowIdx(w, 0).data(Qt::ToolTipRole).toString();
        const QPoint onName(tree->header()->sectionViewportPosition(Fm::FolderModel::ColumnFileName) + 40, tree->visualRect(rowIdx(w, 0)).center().y());
        tree->header()->resizeSection(Fm::FolderModel::ColumnFileMTime, 40);   // so narrow that the date itself is cut: still no name line over it
        QTest::qWait(60);
        const QPoint onDate(tree->header()->sectionViewportPosition(Fm::FolderModel::ColumnFileMTime) + 20, onName.y());
        auto tipAt = [&](const QPoint& pos) {
            QToolTip::hideText();
            QHelpEvent ev(QEvent::ToolTip, pos, tree->viewport()->mapToGlobal(pos));
            for(int i = 0; i < 20; ++i) {
                QApplication::sendEvent(tree->viewport(), &ev);
                QTest::qWait(30);
                if(QWidget* tip = visibleTip()) return tipPlainLines(tip);
            }
            return QStringList();
        };
        const QStringList onNameLines = tipAt(onName);
        QVERIFY2(onNameLines.size() > info.split(QLatin1Char('\n')).size(), "the cut name on the Name cell: name line added");
        QCOMPARE(tipAt(onDate).join(QLatin1Char('\n')), info);
    }

    // Explorer does not grow a selected or hovered label: nothing below the cell changes (the pixels under it are the same as unselected)
    void selectingOrHoveringACutLabelDoesNotGrowIt_data() { QTest::addColumn<QString>("mode"); QTest::newRow("l") << QStringLiteral("l"); QTest::newRow("m") << QStringLiteral("m"); QTest::newRow("xl") << QStringLiteral("xl"); }
    void selectingOrHoveringACutLabelDoesNotGrowIt() {
        QFETCH(QString, mode);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QStringList names;
        for(int i = 0; i < 24; ++i) names << QStringLiteral("%1 relatorio anual de vendas regionais do exercicio fiscal versao final revisada com muitas palavras a mais para cortar e mais um monte de palavras extras para garantir quatro linhas ate no modo extra grande do explorador.txt").arg(i, 2, 10, QLatin1Char('0'));
        for(const QString& n : names) QVERIFY2(writeFile(dir.filePath(n), 1), qPrintable(n));
        auto w = open(false, mode.toLatin1().constData(), dir.path());
        QTRY_VERIFY(w.view->model()->rowCount() == names.size());
        auto* list = qobject_cast<QListView*>(w.child);
        away(w);
        const QModelIndex idx = rowIdx(w, 0);
        QVERIFY(explorerLabelIsCut(list, idx));
        const QRect plate = plateOf(w, 0), cell = list->visualRect(idx);
        const QRect below(cell.left(), plate.bottom() + 2, cell.width(), qMax(10, qMin(40, list->viewport()->height() - plate.bottom() - 4)));
        auto crop = [&](const QImage& img) { const double r = img.devicePixelRatio(); return img.copy(QRect(int(below.left() * r), int(below.top() * r), int(below.width() * r), int(below.height() * r))); };
        const QImage before = crop(grabSettled(list->viewport()));
        list->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect);
        list->setCurrentIndex(idx);
        QTest::qWait(60);
        const QImage selected = crop(grabSettled(list->viewport()));
        QCOMPARE(selected, before);                                  // the label stays at its size: no pixel below it changes
        QCOMPARE(plateOf(w, 0), plate);                              // and neither does the plate
        hoverRow(w, 0, plate.center());
        const QImage hovered = crop(grabSettled(list->viewport()));
        QCOMPARE(hovered, before);
    }

    // the wrapping rule of the name in the tip
    void tipNameWrapsAtWordsThenAnywhere() {
        const QFont font = QToolTip::font();
        const QFontMetrics fm(font);
        const int maxW = 399;
        // words: no line breaks inside a word that fits a line, every line within the width, nothing lost
        QString words;
        for(int i = 0; i < 25; ++i) words += QStringLiteral("palavra%1 ").arg(i);
        words = words.trimmed() + QStringLiteral(".txt");
        QStringList lines = explorerWrapTipName(words, font, maxW);
        QVERIFY(lines.size() >= 2);
        QCOMPARE(lines.join(QLatin1Char(' ')).simplified(), words);
        for(const QString& l : lines) QVERIFY2(fm.horizontalAdvance(l) <= maxW, qPrintable(l));
        for(const QString& l : lines.mid(0, lines.size() - 1)) QVERIFY2(!l.endsWith(QLatin1Char(' ')), qPrintable(l));
        for(const QString& l : lines.mid(1)) QVERIFY2(!l.startsWith(QLatin1Char(' ')), qPrintable(l));
        // one token: breaks anywhere, nothing lost, every line within the width
        const QString token = QString(200, QLatin1Char('W')) + QStringLiteral(".txt");
        lines = explorerWrapTipName(token, font, maxW);
        QVERIFY(lines.size() >= 3);
        QCOMPARE(lines.join(QString()), token);
        for(const QString& l : lines) QVERIFY2(fm.horizontalAdvance(l) <= maxW, qPrintable(l));
        // a short name stays on one line, a single character too
        QCOMPARE(explorerWrapTipName(QStringLiteral("a.txt"), font, maxW), QStringList{QStringLiteral("a.txt")});
        QCOMPARE(explorerWrapTipName(QStringLiteral("x"), font, maxW), QStringList{QStringLiteral("x")});
    }

    // Nothing runs per item: Ctrl+A on a big folder, painting and resting costs no cut test; the help event tests ONE item
#ifdef EXPLORER_TEST_HOOKS
    void ctrlAAndPaintRunNoCutTestAndTheTipRunsOne() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for(int i = 0; i < 600; ++i) QVERIFY(writeFile(dir.filePath(QStringLiteral("arquivo com um nome razoavelmente longo numero %1 para ocupar linhas.txt").arg(i)), 1));
        auto w = open(false, "l", dir.path());
        QTRY_VERIFY(w.view->model()->rowCount() == 600);
        away(w);
        explorerLabelCutCallsForTests(true);
        w.child->setFocus();
        QTest::keyClick(w.child, Qt::Key_A, Qt::ControlModifier);
        QTest::qWait(150);
        (void)grabSettled(w.child->viewport());
        w.child->viewport()->update();
        QTest::qWait(150);
        QCOMPARE(explorerLabelCutCallsForTests(false), 0);          // 600 selected, repainted: not one test of a label
        QToolTip::hideText();
        (void)tipLinesOf(w, 3);
        QVERIFY2(explorerLabelCutCallsForTests(false) >= 1 && explorerLabelCutCallsForTests(false) <= 3, qPrintable(QString::number(explorerLabelCutCallsForTests(false))));   // the one item under the pointer
    }
#endif

    // CPU time of the thread: one cut test on a 50 000-item folder costs what it costs on a folder of 5, and Ctrl+A is not slower to paint
    void cutTestCostDoesNotGrowWithTheFolder() {
        auto cpuNs = [] { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec; };
        auto make = [](int n, QStandardItemModel& model) {
            for(int i = 0; i < n; ++i) model.appendRow(new QStandardItem(QStringLiteral("Relatório de vendas do trimestre número %1 versão final revisada.txt").arg(i)));
        };
        qint64 perCall[2];
        int k = 0;
        for(const int n : {5, 50000}) {
            QStandardItemModel model;
            make(n, model);
            QListView list;
            list.setViewMode(QListView::IconMode);
            list.setUniformItemSizes(true);
            list.setIconSize(QSize(96, 96));
            list.setGridSize(QSize(116, 132));
            list.setModel(&model);
            list.resize(900, 600);
            list.show();
            QVERIFY(QTest::qWaitForWindowExposed(&list));
            list.selectAll();
            qint64 best = -1;
            for(int round = 0; round < 3; ++round) {
                const qint64 t0 = cpuNs();
                for(int i = 0; i < 200; ++i) (void)explorerLabelIsCut(&list, model.index(i % qMin(n, 5), 0));
                const qint64 t = (cpuNs() - t0) / 200;
                best = best < 0 ? t : qMin(best, t);
            }
            perCall[k++] = best;
        }
        qInfo() << "label cut test, CPU ns per call: 5 items" << perCall[0] << " 50000 items" << perCall[1];
        // (Debug build: a handful of microseconds. The point is that the two numbers are of the same order.)
        QVERIFY2(perCall[1] < 8 * perCall[0] + 200000, qPrintable(QStringLiteral("%1 vs %2 ns").arg(perCall[1]).arg(perCall[0])));
        QVERIFY2(perCall[1] < 2000000, qPrintable(QString::number(perCall[1])));
    }

    // ---- captures for the eye (not a check): W17H_CAPTURE_DIR=<dir> saves one PNG per mode / theme with the hover, selected and ------
    // selected+hover states of the measured fixture; the DPR is the one of the run (QT_SCALE_FACTOR)
    void captureStates() {
        const QString out = qEnvironmentVariable("W17H_CAPTURE_DIR");
        if(out.isEmpty()) QSKIP("set W17H_CAPTURE_DIR to save the captures");
        for(const bool dark : {false, true})
            for(const char* m : {"xl", "l", "m", "s", "list", "details"}) captureOne(out, dark, QString::fromLatin1(m));
    }
    void captureOne(const QString& out, bool dark, const QString& mode) {
        QTemporaryDir dir;
        QVERIFY(dir.isValid() && makeMeasuredFixture(dir.path()));
        QImage tiny(24, 18, QImage::Format_RGB32);
        tiny.fill(QColor(30, 90, 200));
        QVERIFY(tiny.save(dir.filePath(QStringLiteral("foto.png"))));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("pasta2/alfa"))) && writeFile(dir.filePath(QStringLiteral("pasta2/a.txt")), 1800) && writeFile(dir.filePath(QStringLiteral("pasta2/b.txt")), 20));
        auto w = open(dark, mode.toLatin1().constData(), dir.path(), 560);
        QVERIFY(w.child);
        QTRY_VERIFY(w.view->model()->rowCount() >= 30);
        const QString base = QDir(out).filePath(QStringLiteral("%1-%2-dpr%3").arg(QLatin1String(dark ? "dark" : "light"), mode, QString::number(QGuiApplication::primaryScreen()->devicePixelRatio())));
        QVERIFY(QDir().mkpath(out));
        if(mode == QLatin1String("details")) {   // the infotips (one per kind), Details only: the box does not depend on the mode
            for(const char* n : {"pasta2", "pasta1", "arquivo01.txt", "foto.png"}) {
                const QImage tip = itemTip(w, QString::fromLatin1(n));
                QVERIFY2(!tip.isNull(), n);
                QVERIFY(tip.save(QStringLiteral("%1-tip-%2.png").arg(base, QString::fromLatin1(n))));
            }
            QToolTip::hideText();
        }
        w.child->setFocus();
        auto* sel = w.child->selectionModel();
        // rows 0 and 1 (current) selected, hover on row 2: all inside the first screen of every mode (Extra large icons do not scroll)
        sel->select(rowIdx(w, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        sel->select(rowIdx(w, 1), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        sel->setCurrentIndex(rowIdx(w, 1), QItemSelectionModel::NoUpdate);
        hoverRow(w, 2, plateOf(w, 2).center());              // hover on an unselected item next to the selection
        QTest::qWait(150);
        QVERIFY(w.child->viewport()->grab().save(base + QStringLiteral("-hover.png")));
        hoverRow(w, 0, plateOf(w, 0).center());              // hover on a selected, non-current item (the emphasised look)
        QTest::qWait(150);
        QVERIFY(w.child->viewport()->grab().save(base + QStringLiteral("-selhover.png")));
        away(w);
    }

    // F-04, the other triggers: a sort and a keyboard scroll with the pointer parked
    void hoverFollowsASortAndAKeyScroll_data() {
        QTest::addColumn<QString>("mode");
        for(const char* m : {"details", "m", "list"}) QTest::newRow(m) << QString::fromLatin1(m);
    }
    void hoverFollowsASortAndAKeyScroll() {
        if(!realPointer()) QSKIP("real pointer events need DPR 1 on the 800x600 offscreen screen");
        QFETCH(QString, mode);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for(int i = 0; i < 300; ++i) QVERIFY(writeFile(dir.filePath(QStringLiteral("arquivo-%1.txt").arg(i, 3, 10, QLatin1Char('0'))), 3));
        auto w = open(false, mode.toLatin1().constData(), dir.path(), 520);
        QVERIFY(w.child);
        QTRY_VERIFY(w.view->model()->rowCount() == 300);
        w.view->model()->sort(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);   // the folder's sort order outlives the previous window
        QTest::qWait(250);
        const QPoint pos = plateOf(w, 3).center();
        QTest::mouseMove(w.child->viewport(), pos);
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), hoverUnderCursor(w));
        const QPoint global = QCursor::pos();
        const QString before = rowIdx(w, hoverUnderCursor(w) - 1).data().toString();
        QCOMPARE(before, QStringLiteral("arquivo-003.txt"));
        // sort by name, descending: another item is under the parked pointer
        w.view->model()->sort(Fm::FolderModel::ColumnFileName, Qt::DescendingOrder);
        QTest::qWait(250);
        QCOMPARE(QCursor::pos(), global);
        QTRY_VERIFY2(hoverUnderCursor(w) > 0 && rowIdx(w, hoverUnderCursor(w) - 1).data().toString() != before, "the sort moved another item under the pointer");
        const int afterSort = hoverUnderCursor(w);
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), afterSort);
        // a keyboard scroll (End / PageDown move the view without any pointer event)
        w.child->setFocus();
        w.child->selectionModel()->setCurrentIndex(rowIdx(w, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::keyClick(w.child, Qt::Key_End);
        QTest::qWait(250);
        QCOMPARE(QCursor::pos(), global);
        QVERIFY2(w.child->verticalScrollBar()->value() > 0 || w.child->horizontalScrollBar()->value() > 0, "the keyboard scrolled");
        QTRY_COMPARE(w.child->property("explorerHoverRow").toInt(), hoverUnderCursor(w));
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
        QTemporaryDir content;
        QVERIFY(content.isValid() && QDir().mkpath(content.filePath(QStringLiteral("p/sub"))) && writeFile(content.filePath(QStringLiteral("p/f.txt")), 20));
        QString full;
        for(int i = 0; i < 20 && !full.contains(QStringLiteral("Files:")); ++i) full = explorerInfoTipText(QStringLiteral("p"), true, 0, m, m, content.filePath(QStringLiteral("p")));
        // p11: the folder size line of the tip (added while the tip is up), in English
        ExplorerFolderSizeStatus st;
        st.kind = ExplorerFolderSizeStatus::Done;
        st.bytes = 20;
        const QString sizeDone = explorerFolderSizeTipLine(st);
        st.kind = ExplorerFolderSizeStatus::Walking;
        st.walking = true;
        st.bytes = 0;
        const QString sizeStart = explorerFolderSizeTipLine(st);
        st.files = 3;
        st.bytes = 1258292;   // 1.2000004 MB (the tip truncates like Explorer: 1258291 is 1,19)
        const QString sizeGrowing = explorerFolderSizeTipLine(st);
        QLocale::setDefault(previous);
        QCoreApplication::removeTranslator(&en);
        QVERIFY(QCoreApplication::installTranslator(&translator_));
        QCOMPARE(doc, QStringLiteral("Type: Text Document\nSize: 602 bytes\nDate modified: 11/25/2026 9:26 PM"));
        QCOMPARE(pic, QStringLiteral("Item type: PNG File\nDimensions: 256 x 180\nSize: 4.88 KB"));
        QCOMPARE(dir, QStringLiteral("Date created: 11/25/2026 9:26 PM\nEmpty folder"));
        QCOMPARE(med, QStringLiteral("Item type: MP3 File\nSize: 4.00 KB"));
        QCOMPARE(full, QStringLiteral("Date created: 11/25/2026 9:26 PM\nFolders: sub\nFiles: f.txt"));
        QCOMPARE(sizeDone, QStringLiteral("Size: 20 bytes"));
        QCOMPARE(sizeStart, QStringLiteral("Size: calculating…"));
        QCOMPARE(sizeGrowing, QStringLiteral("Size: 1.20 MB (calculating…)"));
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
