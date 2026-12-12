// SPDX-License-Identifier: GPL-2.0-or-later
// p12 (rename editor, owner's recording of Windows 11): in the icon views the rename editor of a long name grows DOWNWARDS over the rows
// below and shows the whole name (box as wide as the item plate, 1 px border, the base name selected), it follows the text while the user
// types, and the grid under it does not move. A slow click (a single click on the label of the item that is already the only selected and
// current one, after the double-click interval) opens the same editor; a double click still opens the item.
// Real offscreen MainWindow, real key/pointer events. DPR 1 / 1.5 / 2 from CTest (1920x1080-logical offscreen screen).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/folderitemdelegate.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QListView>
#include <QTreeView>
#include <QTextEdit>
#include <QLineEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextLayout>
#include <QImage>
#include <QAction>
#include <QStyleHints>
#include "settings.h"

using namespace PCManFM;

namespace {
bool writeFile(const QString& path) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write("x");
    return true;
}
QString r2s(const QRect& r) { return QStringLiteral("(%1,%2 %3x%4)").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }
// 196 characters with no space (the recording: a hash name), and one with spaces
const QString kHash = QStringLiteral("65d1446fc3e9afa2d0cb2d0c9e500eab6a54721d66024e6c0aae5c674ec28045");
QString longHashName() { return kHash + kHash + kHash.left(64) + QStringLiteral(".png"); }
const QString kSpaced = QStringLiteral("Gravação de tela 2026-12-10 133520 relatório final da reunião de planejamento do trimestre.mp4");
const QString kLast = QStringLiteral("zz último item com um nome bem comprido que ocupa muitas linhas no editor de renomear.txt");   // sorts last
const QString kTwoWords = QStringLiteral("Planilha de custos 2026.xlsx");   // 1, 2 or 3 lines depending on the mode
const QString kFolder = QStringLiteral("Pasta com um nome bem comprido para ocupar varias linhas");
int lineCount(QTextEdit* te) {
    int n = 0;
    for(QTextBlock b = te->document()->begin(); b.isValid(); b = b.next()) n += b.layout() ? b.layout()->lineCount() : 0;
    return n;
}
}

class RenameEditorTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;

    struct Win {
        std::unique_ptr<MainWindow> window;
        View* view = nullptr;
        QAbstractItemView* child = nullptr;
        QListView* list = nullptr;
    };
    Win open(bool dark, const QString& mode, const QString& dir = QString()) {
        Win w;
        QPalette p = QApplication::palette();
        p.setColor(QPalette::Base, dark ? QColor(32, 32, 32) : QColor(255, 255, 255));
        p.setColor(QPalette::Text, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
        QApplication::setPalette(p);
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath((dir.isEmpty() ? fixture_.path() : dir).toUtf8().constData())));
        w.window->resize(1104, 760);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        (void)QTest::qWaitForWindowActive(w.window.get());
        QTest::qWait(150);
        if(!explorerApplyViewMode(w.window->currentPage(), mode.toLatin1().constData())) return w;
        w.view = w.window->currentPage()->folderView();
        w.child = w.view->childView();
        w.list = qobject_cast<QListView*>(w.child);
        QTest::qWait(250);
        return w;
    }
    static QModelIndex byName(const Win& w, const QString& name) {
        auto* m = w.view->model();
        for(int r = 0; r < m->rowCount(); ++r)
            if(m->index(r, 0).data(Qt::DisplayRole).toString() == name) return m->index(r, 0);
        return QModelIndex();
    }
    static QHash<int, QRect> layoutOf(const Win& w) {
        QHash<int, QRect> out;
        auto* m = w.view->model();
        for(int r = 0; r < m->rowCount(); ++r) out.insert(r, w.child->visualRect(m->index(r, 0)));
        return out;
    }
    static void select(const Win& w, const QModelIndex& idx) {
        w.child->setFocus();
        w.child->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect);
        w.child->scrollTo(idx);
        QTest::qWait(30);
    }
    // F2 / Rename, as the user gives it (MainWindow's action; it is enabled once libfm reports the new selection, ~200 ms)
    static QTextEdit* f2(const Win& w, const QModelIndex& idx) {
        select(w, idx);
        auto* rename = w.window->findChild<QAction*>(QStringLiteral("actionRename"));
        if(!rename) return nullptr;
        for(int i = 0; i < 200 && !rename->isEnabled(); ++i) QTest::qWait(10);
        QTest::qWait(250);   // libfm's selection-changed timer (200 ms) updates the actions
        rename->trigger();
        QTextEdit* te = nullptr;
        for(int i = 0; i < 100 && !te; ++i) {
            QTest::qWait(10);
            te = w.child->viewport()->findChild<QTextEdit*>();
        }
        QTest::qWait(60);   // the delegate's queued selection and our queued fit
        return te;
    }
    // the label's first line top, as libfm's FolderItemDelegate lays it out (cell top + margin + icon + 2)
    static int labelTop(const Win& w, const QModelIndex& idx) {
        QSize margins(3, 3);
        if(auto* d = dynamic_cast<Fm::FolderItemDelegate*>(w.list->itemDelegateForColumn(0))) margins = d->getMargins();
        return w.list->visualRect(idx).top() + margins.height() + w.list->iconSize().height() + 2;
    }
    // Owner (0.3.2 photo): the box is as tall as the lines of the name, no more. Height = lines x the label's line pitch (font line spacing,
    // libfm's drawText) + 1 px border + 1 px padding above and below (the recording: 2 + 20 x lines + 2 at 125 %).
    static int expectedHeight(QTextEdit* te) { return lineCount(te) * QFontMetrics(te->font()).lineSpacing() + 4; }
    static QString heights(QTextEdit* te) {
        return QStringLiteral(" height %1, lines %2, pitch %3, leading %4, doc %5").arg(te->height()).arg(lineCount(te))
            .arg(QFontMetrics(te->font()).lineSpacing()).arg(QFontMetrics(te->font()).leading()).arg(te->document()->size().height());
    }
    static void modes() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("mode");
        for(const bool dark : {false, true})
            for(const char* m : {"xl", "l", "m"})
                QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(QLatin1String(dark ? "dark" : "light"), QLatin1String(m)))) << dark << QString::fromLatin1(m);
    }
    static QColor borderColour(bool dark) { return dark ? QColor(0xff, 0xff, 0xff) : QColor(0, 0, 0); }
    static QColor fillColour(bool dark) { return dark ? QColor(0x21, 0x21, 0x21) : QColor(0xff, 0xff, 0xff); }
    static bool near(const QColor& a, const QColor& b, int tol = 12) {
        return qAbs(a.red() - b.red()) <= tol && qAbs(a.green() - b.green()) <= tol && qAbs(a.blue() - b.blue()) <= tol;
    }
    static QString hex(const QColor& c) { return c.name(QColor::HexRgb); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        QVERIFY(d.mkdir(kFolder));
        QVERIFY(d.mkdir(QStringLiteral("Alfa")));
        QVERIFY(writeFile(d.filePath(longHashName())));
        QVERIFY(writeFile(d.filePath(kSpaced)));
        QVERIFY(writeFile(d.filePath(kLast)));
        QVERIFY(writeFile(d.filePath(kTwoWords)));
        // enough short items for rows below the long ones in every mode, and one per data row for the typing test
        for(int i = 0; i < 24; ++i) QVERIFY(writeFile(d.filePath(QStringLiteral("z%1.txt").arg(i, 2, 10, QLatin1Char('0')))));
        for(const char* t : {"light", "dark"})
            for(const char* m : {"xl", "l", "m"}) QVERIFY(writeFile(d.filePath(QStringLiteral("b-%1-%2.mp3").arg(QLatin1String(t), QLatin1String(m)))));
    }

    // The recording: F2/Renomear on a long name opens a box as wide as the plate that holds the WHOLE name on as many lines as it needs, drawn
    // over the row below (the grid does not move), 1 px border, the base name selected; Esc closes it and nothing is renamed.
    void longNameEditorShowsTheWholeNameOverTheRowBelow_data() { modes(); }
    void longNameEditorShowsTheWholeNameOverTheRowBelow() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode);
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, longHashName()).isValid());
        int overflowing = 0;
        QHash<int, int> linesSeen;
        for(const QString& name : {longHashName(), kSpaced, kFolder, kTwoWords, QStringLiteral("z00.txt")}) {
            const QModelIndex idx = byName(w, name);
            QVERIFY(idx.isValid());
            select(w, idx);   // scrolls the item into view first: the layout and the plate are taken where the editor opens
            const auto before = layoutOf(w);
            const QRect plate = explorerCellPlateRect(w.list, idx), cell = w.list->visualRect(idx);
            QPointer<QTextEdit> te = f2(w, idx);
            QVERIFY2(te, qPrintable(name + QStringLiteral(": no editor")));
            if(const QByteArray shots = qgetenv("RENAME_EDITOR_SHOTS"); !shots.isEmpty()) {
                const QString file = QStringLiteral("%1/%2-%3-%4-dpr%5.png").arg(QString::fromLocal8Bit(shots), QLatin1String(dark ? "dark" : "light"), mode)
                                         .arg(name == kFolder ? QStringLiteral("folder") : name == kSpaced ? QStringLiteral("spaced") : name == kTwoWords ? QStringLiteral("words") : name.startsWith(QLatin1Char('z')) ? QStringLiteral("short") : QStringLiteral("hash"))
                                         .arg(te->devicePixelRatioF());
                w.window->grab().save(file);
            }
            const QString what = QStringLiteral("%1 [%2] editor %3 cell %4 plate %5 viewport %6").arg(name, mode, r2s(te->geometry()), r2s(cell), r2s(plate), r2s(w.list->viewport()->rect()));
            QCOMPARE(te->toPlainText(), name);
            // the base name is selected (folders: all of it)
            const bool isDir = name == kFolder;
            QCOMPARE(te->textCursor().selectedText(), isDir ? name : name.left(name.lastIndexOf(QLatin1Char('.'))));
            // whole name visible: the document fits the editor's viewport, nothing scrolled away, the editor inside the visible viewport
            QVERIFY2(te->document()->size().height() <= te->viewport()->height() + 0.5, qPrintable(what + QStringLiteral(" doc %1 > viewport %2").arg(te->document()->size().height()).arg(te->viewport()->height())));
            QCOMPARE(te->verticalScrollBar()->value(), 0);
            QVERIFY2(w.list->viewport()->rect().contains(te->geometry()), qPrintable(what));
            // exactly as tall as its lines: no empty room below the text
            QVERIFY2(te->height() == expectedHeight(te), qPrintable(what + heights(te)));
            if(name == QLatin1String("z00.txt")) QVERIFY2(lineCount(te) == 1, qPrintable(what + heights(te)));
            ++linesSeen[qMin(lineCount(te), 3)];
            // as wide as the plate, on the plate; the first line where the label's first line was (border + padding above it)
            QVERIFY2(te->x() == plate.x() && te->width() == plate.width(), qPrintable(what));
            QVERIFY2(te->y() == labelTop(w, idx) - 2, qPrintable(what + QStringLiteral(" label top %1").arg(labelTop(w, idx))));
            // over the row below: a name taller than the room under the icon reaches past its own cell; the grid did not move; the editor is
            // the topmost widget there
            const bool needsMore = te->document()->size().height() > cell.bottom() + 1 - labelTop(w, idx);
            if(needsMore) {
                ++overflowing;
                QVERIFY2(te->geometry().bottom() > cell.bottom(), qPrintable(what + QStringLiteral(": the editor stays inside the cell")));
            }
            QCOMPARE(layoutOf(w), before);
            const QPoint below(te->geometry().center().x(), te->geometry().bottom() - 3);
            QWidget* top = w.list->viewport()->childAt(below);
            QVERIFY2(top && (top == te || te->isAncestorOf(top)), qPrintable(what + QStringLiteral(": not on top")));
            // pixels: 1 px border of the measured colour, the fill inside it (bottom edge, over the next row)
            const qreal dpr = te->devicePixelRatioF();
            const QImage vpImg = w.list->viewport()->grab().toImage();
            const int bx = int(std::lround(te->geometry().center().x() * dpr));
            const int by = int(std::floor((te->geometry().bottom() + 0.5) * dpr));
            QVERIFY2(near(vpImg.pixelColor(bx, by), borderColour(dark)), qPrintable(what + QStringLiteral(" bottom border %1").arg(hex(vpImg.pixelColor(bx, by)))));
            const int inside = int(std::floor((te->geometry().bottom() - 1 + 0.5) * dpr)) - (dpr > 1.01 ? 1 : 0);
            QVERIFY2(!near(vpImg.pixelColor(bx, inside), borderColour(dark), 40), qPrintable(what + QStringLiteral(" border thicker than 1 px: %1").arg(hex(vpImg.pixelColor(bx, inside)))));
            const QImage edImg = te->grab().toImage();
            const QColor leftEdge = edImg.pixelColor(0, edImg.height() - int(3 * dpr));
            QVERIFY2(near(leftEdge, borderColour(dark)), qPrintable(what + QStringLiteral(" left border %1").arg(hex(leftEdge))));
            const QColor fill = edImg.pixelColor(int(std::ceil(2 * dpr)), edImg.height() - int(std::ceil(2 * dpr)) - 1);
            QVERIFY2(near(fill, fillColour(dark)), qPrintable(what + QStringLiteral(" fill %1").arg(hex(fill))));
            // Esc: closed, nothing renamed, the grid as before
            QTest::keyClick(te, Qt::Key_Escape);
            QTRY_VERIFY(!te || !te->isVisible());
            QTest::qWait(50);
            QVERIFY(QFileInfo::exists(QDir(fixture_.path()).filePath(name)));
            QCOMPARE(layoutOf(w), before);
        }
        QVERIFY2(overflowing > 0, "no name of the fixture is taller than its cell in this mode: the case is not exercised");
        QVERIFY2(linesSeen.value(1) > 0 && linesSeen.value(3) > 0, "the fixture lacks a one-line or a long name in this mode");
    }

    // The box follows the text while typing (grows with each line, shrinks back), Enter renames
    void editorGrowsAndShrinksWhileTyping_data() { modes(); }
    void editorGrowsAndShrinksWhileTyping() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        const QString from = QStringLiteral("b-%1-%2.mp3").arg(QLatin1String(dark ? "dark" : "light"), mode);
        const QString to = QStringLiteral("renomeado-%1-%2.mp3").arg(QLatin1String(dark ? "dark" : "light"), mode);
        auto w = open(dark, mode);
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, from).isValid());
        const QModelIndex idx = byName(w, from);
        QPointer<QTextEdit> te = f2(w, idx);
        QVERIFY(te);
        const auto before = layoutOf(w);   // after F2: opening it scrolls the item into view
        QCOMPARE(te->textCursor().selectedText(), from.left(from.size() - 4));
        QTest::keyClicks(te, QStringLiteral("renomeado-%1-%2").arg(QLatin1String(dark ? "dark" : "light"), mode));
        QTest::qWait(30);
        const int h1 = te->height(), lines1 = lineCount(te);
        const QString tail = QStringLiteral("_com_um_texto_bem_comprido_digitado_pelo_usuario_que_quebra_em_varias_linhas");
        QTest::keyClicks(te, tail);
        QTest::qWait(30);
        const QString what = QStringLiteral("[%1] h1 %2 (%3 lines) now %4 (%5 lines)").arg(mode).arg(h1).arg(lines1).arg(te->height()).arg(lineCount(te));
        QVERIFY2(lineCount(te) > lines1 && te->height() > h1, qPrintable(what));
        QVERIFY2(te->document()->size().height() <= te->viewport()->height() + 0.5, qPrintable(what));
        QCOMPARE(layoutOf(w), before);
        for(int i = 0; i < tail.size(); ++i) QTest::keyClick(te, Qt::Key_Backspace);
        QTest::qWait(30);
        QVERIFY2(te->height() == h1 && lineCount(te) == lines1, qPrintable(what + QStringLiteral(" back to %1").arg(te->height())));
        QVERIFY2(h1 == expectedHeight(te), qPrintable(what + heights(te)));
        // erase down to one short line: the box shrinks to one line, then type the name again
        const QString typed = QStringLiteral("renomeado-%1-%2").arg(QLatin1String(dark ? "dark" : "light"), mode);
        for(int i = 0; i < typed.size() - 3; ++i) QTest::keyClick(te, Qt::Key_Backspace);
        QTest::qWait(30);
        QVERIFY2(lineCount(te) == 1 && te->height() == QFontMetrics(te->font()).lineSpacing() + 4, qPrintable(what + QStringLiteral(" one line:") + heights(te)));
        QTest::keyClicks(te, typed.mid(3));
        QTest::qWait(30);
        QVERIFY2(te->height() == h1, qPrintable(what + heights(te)));
        QTest::keyClick(te, Qt::Key_Return);
        QTRY_VERIFY(QFileInfo::exists(QDir(fixture_.path()).filePath(to)));
        QVERIFY(!QFileInfo::exists(QDir(fixture_.path()).filePath(from)));
        QVERIFY(QFile::rename(QDir(fixture_.path()).filePath(to), QDir(fixture_.path()).filePath(from)));
    }

    // 0.3.3 clean-system test: after the editor of a long name shrank to one line, the item's OLD label (2-3 cut lines on the plate) showed
    // around and below it. Windows paints only the editor while the item is being renamed: no label ink outside the box, and the room the
    // taller box covered (over the row below) is repainted with what is there.
    void shrunkEditorShowsNoOldLabel_data() { modes(); }
    void shrunkEditorShowsNoOldLabel() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode);
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, longHashName()).isValid());
        const QModelIndex idx = byName(w, longHashName());
        select(w, idx);
        QTest::qWait(300);
        const qreal dpr = w.list->viewport()->devicePixelRatioF();
        const QImage base = w.list->viewport()->grab().toImage();   // selected, no editor: the cut label on its plate
        const QRect cell = w.list->visualRect(idx), plate = explorerCellPlateRect(w.list, idx);
        const QRect item = cell.united(plate);
        const int lt = labelTop(w, idx);
        const auto lum = [](const QColor& c) { return c.red() * 299 + c.green() * 587 + c.blue() * 114; };
        const auto devRect = [dpr](const QRect& r) {
            return QRect(QPoint(int(std::ceil(r.left() * dpr)), int(std::ceil(r.top() * dpr))), QPoint(int(std::floor((r.right() + 1) * dpr)) - 1, int(std::floor((r.bottom() + 1) * dpr)) - 1));
        };
        // the label's ink in this theme: the darkest (light) / brightest (dark) pixel of the resting label
        QColor ink = dark ? QColor(0, 0, 0) : QColor(255, 255, 255);
        const QRect labelDev = devRect(QRect(item.left(), lt, item.width(), item.bottom() + 1 - lt)).intersected(base.rect());
        for(int y = labelDev.top(); y <= labelDev.bottom(); ++y)
            for(int x = labelDev.left(); x <= labelDev.right(); ++x) {
                const QColor c = base.pixelColor(x, y);
                if(dark ? lum(c) > lum(ink) : lum(c) < lum(ink)) ink = c;
            }
        QPointer<QTextEdit> te = f2(w, idx);
        QVERIFY(te);
        const QRect big = te->geometry();
        QTest::keyClick(te, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClicks(te, QStringLiteral("x"));
        QTest::qWait(60);
        QCOMPARE(te->toPlainText(), QStringLiteral("x"));
        QCOMPARE(lineCount(te), 1);
        const QRect small = te->geometry();
        const QImage now = w.list->viewport()->grab().toImage();
        if(const QByteArray shots = qgetenv("RENAME_EDITOR_SHOTS"); !shots.isEmpty())
            w.window->grab().save(QStringLiteral("%1/shrunk-%2-%3-dpr%4.png").arg(QString::fromLocal8Bit(shots), QLatin1String(dark ? "dark" : "light"), mode).arg(dpr));
        const QString what = QStringLiteral("[%1 %2 dpr %3] cell %4 plate %5 editor %6 -> %7 ink %8").arg(QLatin1String(dark ? "dark" : "light"), mode).arg(dpr)
                                 .arg(r2s(cell), r2s(plate), r2s(big), r2s(small), hex(ink));
        // 1. the item's own room outside the box: beside and below the one-line editor, no ink of the old label
        const QRegion outside = QRegion(QRect(item.left(), small.top(), item.width(), item.bottom() + 1 - small.top())) - small.adjusted(-1, -1, 1, 1);
        int inked = 0;
        QPoint firstInk;
        for(const QRect& r : outside) {
            const QRect d = devRect(r).intersected(now.rect());
            for(int y = d.top(); y <= d.bottom(); ++y)
                for(int x = d.left(); x <= d.right(); ++x)
                    if(near(now.pixelColor(x, y), ink, 40)) { if(!inked++) firstInk = QPoint(x, y); }
        }
        QVERIFY2(inked == 0, qPrintable(what + QStringLiteral(": %1 pixels of the old label's ink around the shrunk editor (first at %2,%3 device px)").arg(inked).arg(firstInk.x()).arg(firstInk.y())));
        // 2. where the tall box was, past this item (the row below): exactly what was there before the editor opened
        const QRegion uncovered = QRegion(big) - QRegion(item) - QRegion(small.adjusted(-1, -1, 1, 1));
        int stale = 0;
        for(const QRect& r : uncovered) {
            const QRect d = devRect(r).intersected(now.rect());
            for(int y = d.top(); y <= d.bottom(); ++y)
                for(int x = d.left(); x <= d.right(); ++x)
                    if(!near(now.pixelColor(x, y), base.pixelColor(x, y), 8)) ++stale;
        }
        QVERIFY2(stale == 0, qPrintable(what + QStringLiteral(": %1 pixels left over by the taller box").arg(stale)));
        // 3. growing again (typing a long name) covers the room again; still no old ink below the box inside the item
        QTest::keyClicks(te, QStringLiteral("_um_nome_novo_bem_comprido_para_quebrar_em_algumas_linhas"));
        QTest::qWait(60);
        QVERIFY2(lineCount(te) > 1, qPrintable(what));
        const QImage grown = w.list->viewport()->grab().toImage();
        const QRegion besideGrown = QRegion(QRect(item.left(), te->y(), item.width(), item.bottom() + 1 - te->y())) - te->geometry().adjusted(-1, -1, 1, 1);
        inked = 0;
        for(const QRect& r : besideGrown) {
            const QRect d = devRect(r).intersected(grown.rect());
            for(int y = d.top(); y <= d.bottom(); ++y)
                for(int x = d.left(); x <= d.right(); ++x)
                    if(near(grown.pixelColor(x, y), ink, 40)) ++inked;
        }
        QVERIFY2(inked == 0, qPrintable(what + QStringLiteral(": %1 ink pixels beside the grown editor %2").arg(inked).arg(r2s(te->geometry()))));
        QTest::keyClick(te, Qt::Key_Escape);
        QTRY_VERIFY(!te || !te->isVisible());
        QTest::qWait(60);
        // closed: the label is back exactly as it was
        const QImage after = w.list->viewport()->grab().toImage();
        int differ = 0;
        for(int y = labelDev.top(); y <= labelDev.bottom(); ++y)
            for(int x = labelDev.left(); x <= labelDev.right(); ++x)
                if(!near(after.pixelColor(x, y), base.pixelColor(x, y), 8)) ++differ;
        QVERIFY2(differ == 0, qPrintable(what + QStringLiteral(": the label differs after Esc in %1 pixels").arg(differ)));
        QVERIFY(QFileInfo::exists(QDir(fixture_.path()).filePath(longHashName())));
    }

    // CHOICE (not measured): the box never runs past the bottom of the visible list; what does not fit scrolls inside it
    void editorStopsAtTheBottomOfTheViewport() {
        auto w = open(true, QStringLiteral("l"));
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, kLast).isValid());
        const QModelIndex idx = byName(w, kLast);   // in the last row of the grid
        w.window->resize(1104, 260);   // the window's minimum: a list about 260 px tall
        QTest::qWait(200);
        select(w, idx);
        w.child->scrollToTop();
        QTest::qWait(60);
        // scroll until the visible list ends two lines below the label's top
        const int want = labelTop(w, idx) + 2 * QFontMetrics(w.list->font()).lineSpacing() + 4 - w.list->viewport()->height();
        QVERIFY2(want > 0 && want <= w.list->verticalScrollBar()->maximum(), qPrintable(QStringLiteral("scroll %1 of %2").arg(want).arg(w.list->verticalScrollBar()->maximum())));
        w.list->verticalScrollBar()->setValue(want);
        QTest::qWait(60);
        QTextEdit* te = nullptr;
        QTest::qWait(250);
        w.window->findChild<QAction*>(QStringLiteral("actionRename"))->trigger();
        for(int i = 0; i < 100 && !te; ++i) { QTest::qWait(10); te = w.child->viewport()->findChild<QTextEdit*>(); }
        QVERIFY(te);
        QTest::qWait(60);
        const QString what = QStringLiteral("editor %1 viewport %2").arg(r2s(te->geometry()), r2s(w.list->viewport()->rect()));
        QVERIFY2(te->geometry().bottom() <= w.list->viewport()->rect().bottom(), qPrintable(what));
        QVERIFY2(te->document()->size().height() > te->viewport()->height(), qPrintable(what + QStringLiteral(": the case needs a cut")));
        QTest::keyClick(te, Qt::Key_End, Qt::ControlModifier);
        QTest::qWait(20);
        QVERIFY2(te->verticalScrollBar()->value() > 0, qPrintable(what + QStringLiteral(": the end of the name cannot be reached")));
        QTest::keyClick(te, Qt::Key_Escape);
    }

    // Owner (0.3.2 photo): New > Folder opens the editor on "Nova pasta": one line tall, not the label area of the cell
    void newFolderEditorIsOneLineTall_data() { modes(); }
    void newFolderEditorIsOneLineTall() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode);
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, QStringLiteral("Alfa")).isValid());
        auto* newFolder = w.window->findChild<QAction*>(QStringLiteral("actionNewFolder"));
        QVERIFY(newFolder);
        QTRY_VERIFY(newFolder->isEnabled());
        newFolder->trigger();
        QTextEdit* te = nullptr;
        for(int i = 0; i < 300 && !te; ++i) { QTest::qWait(10); te = w.child->viewport()->findChild<QTextEdit*>(); }
        QVERIFY(te);
        QTest::qWait(150);
        if(const QByteArray shots = qgetenv("RENAME_EDITOR_SHOTS"); !shots.isEmpty())
            w.window->grab().save(QStringLiteral("%1/newfolder-%2-%3-dpr%4.png").arg(QString::fromLocal8Bit(shots), QLatin1String(dark ? "dark" : "light"), mode).arg(te->devicePixelRatioF()));
        const QString created = te->toPlainText();
        QVERIFY2(created.startsWith(QStringLiteral("Nova pasta")), qPrintable(created));
        const QModelIndex idx = w.child->currentIndex().siblingAtColumn(0);
        const QString what = QStringLiteral("[%1] editor %2 plate %3").arg(mode, r2s(te->geometry()), r2s(explorerCellPlateRect(w.list, idx)));
        QVERIFY2(lineCount(te) == 1, qPrintable(what + heights(te)));
        QVERIFY2(te->height() == QFontMetrics(te->font()).lineSpacing() + 4, qPrintable(what + heights(te)));
        QVERIFY2(te->y() == labelTop(w, idx) - 2, qPrintable(what));
        QTest::keyClick(te, Qt::Key_Escape);   // the folder stays with its default name
        QTest::qWait(100);
        QTRY_VERIFY2(QDir(fixture_.path()).rmdir(created) || !QFileInfo::exists(QDir(fixture_.path()).filePath(created)),
                     qPrintable(created + QStringLiteral(" | ") + QDir(fixture_.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).join(QLatin1Char('|'))));
    }

    // Slow click on the label of the selected item opens the editor; on the icon, on an unselected item, or with two selected it does not
    void slowClickOnTheLabelOpensTheEditor_data() {
        QTest::addColumn<QString>("mode");
        for(const char* m : {"xl", "l", "m", "details"}) QTest::newRow(m) << QString::fromLatin1(m);
    }
    // Owner's request (0.3.3): Ctrl+Z / Ctrl+Y in the multi-line icon editor undo / redo the TEXT, the box shrinks / grows with it, and the
    // window's own Ctrl+Z (the undo of file operations) does not fire while the name is edited.
    void undoInTheIconEditorShrinksAndRedoGrowsTheBox() {
        auto w = open(false, QStringLiteral("l"));
        QVERIFY(w.list);
        const QString from = QStringLiteral("z05.txt");
        QTRY_VERIFY(byName(w, from).isValid());
        int fired = 0;
        auto* fake = new QAction(w.window.get());
        fake->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Z));
        fake->setShortcutContext(Qt::WindowShortcut);
        connect(fake, &QAction::triggered, this, [&fired] { ++fired; });
        w.window->addAction(fake);
        QPointer<QTextEdit> te = f2(w, byName(w, from));
        QVERIFY(te);
        const int h0 = te->height(), lines0 = lineCount(te);
        QTest::keyClick(te, Qt::Key_End);
        QTest::keyClicks(te, QStringLiteral(" com um texto bem comprido que quebra em varias linhas do editor"));
        QTest::qWait(30);
        const int h1 = te->height();
        QVERIFY2(lineCount(te) > lines0 && h1 > h0, qPrintable(QStringLiteral("h0 %1 h1 %2").arg(h0).arg(h1)));
        for(int i = 0; i < 40 && te->toPlainText() != from; ++i) QTest::keyClick(te, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(te->toPlainText(), from);
        QTest::qWait(30);
        QCOMPARE(lineCount(te), lines0);
        QCOMPARE(te->height(), h0);
        QTest::keyClick(te, Qt::Key_Z, Qt::ControlModifier);          // past the start: still the original name, still editing
        QVERIFY(te && te->isVisible());
        QCOMPARE(te->toPlainText(), from);
        for(int i = 0; i < 40 && te->height() < h1; ++i) QTest::keyClick(te, Qt::Key_Y, Qt::ControlModifier);
        QTest::qWait(30);
        QCOMPARE(te->height(), h1);
        QVERIFY(te->toPlainText().endsWith(QStringLiteral("linhas do editor")));
        QCOMPARE(fired, 0);
        QTest::keyClick(te, Qt::Key_Escape);
        QTRY_VERIFY(!te);
        QVERIFY(QFileInfo::exists(QDir(fixture_.path()).filePath(from)));
    }

    void slowClickOnTheLabelOpensTheEditor() {
        QFETCH(QString, mode);
        auto w = open(false, mode);
        QVERIFY(w.child);
        QTRY_VERIFY(byName(w, QStringLiteral("Alfa")).isValid());
        const QModelIndex alfa = byName(w, QStringLiteral("Alfa")), z = byName(w, QStringLiteral("z00.txt"));
        const int dbl = QGuiApplication::styleHints()->mouseDoubleClickInterval();
        QWidget* vp = w.child->viewport();
        const auto editorOpen = [&] { return vp->findChild<QTextEdit*>() || vp->findChild<QLineEdit*>(); };
        QPoint label, icon;
        if(w.list) {
            const QRect plate = explorerCellPlateRect(w.list, alfa);
            label = QPoint(plate.center().x(), labelTop(w, alfa) + 6);
            icon = QPoint(plate.center().x(), w.list->visualRect(alfa).top() + 3 + w.list->iconSize().height() / 2);
        } else {
            const QRect r = w.child->visualRect(alfa);
            label = QPoint(r.left() + w.child->iconSize().width() + 16, r.center().y());
            icon = QPoint(r.left() + 6 + w.child->iconSize().width() / 2, r.center().y());
        }
        QTest::mouseClick(vp, Qt::LeftButton, {}, label);
        QTRY_VERIFY(w.child->selectionModel()->isSelected(alfa));
        QTest::qWait(dbl + 150);
        QVERIFY2(!editorOpen(), "the first click (selecting) opened the editor");
        // on the icon: nothing
        QTest::mouseClick(vp, Qt::LeftButton, {}, icon);
        QTest::qWait(dbl + 200);
        QVERIFY2(!editorOpen(), "a slow click on the ICON opened the editor");
        // on the label: the editor, only after the double-click interval
        QTest::mouseClick(vp, Qt::LeftButton, {}, label);
        QTest::qWait(qMax(20, dbl / 3));
        QVERIFY2(!editorOpen(), "the editor opened before the double-click interval");
        QTRY_VERIFY_WITH_TIMEOUT(editorOpen(), dbl + 1500);
        QWidget* ed = vp->findChild<QTextEdit*>();
        if(!ed) ed = vp->findChild<QLineEdit*>();
        QCOMPARE(w.child->currentIndex().siblingAtColumn(0), alfa);
        QTest::keyClick(ed, Qt::Key_Escape);
        QTRY_VERIFY(!editorOpen() || !ed->isVisible());
        QTest::qWait(dbl + 100);
        // two items selected: a click on the label of one of them only selects it
        w.child->setFocus();
        w.child->selectionModel()->select(z, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        QTest::qWait(30);
        QTest::mouseClick(vp, Qt::LeftButton, {}, label);
        QTest::qWait(dbl + 300);
        QVERIFY2(!editorOpen(), "a click on one of two selected items opened the editor");
        // (a press that moves past the drag distance starts a real drag, whose nested loop offscreen QTest cannot end: not driven here)
    }

    // A double click on the already selected item still opens it (a folder: the window goes in), and no editor appears
    void doubleClickOnTheSelectedItemStillOpensIt_data() {
        QTest::addColumn<QString>("mode");
        for(const char* m : {"l", "details"}) QTest::newRow(m) << QString::fromLatin1(m);
    }
    void doubleClickOnTheSelectedItemStillOpensIt() {
        QFETCH(QString, mode);
        auto w = open(false, mode);
        QVERIFY(w.child);
        QTRY_VERIFY(byName(w, QStringLiteral("Alfa")).isValid());
        const QModelIndex alfa = byName(w, QStringLiteral("Alfa"));
        const int dbl = QGuiApplication::styleHints()->mouseDoubleClickInterval();
        QWidget* vp = w.child->viewport();
        QPoint label;
        if(w.list) label = QPoint(explorerCellPlateRect(w.list, alfa).center().x(), labelTop(w, alfa) + 6);
        else { const QRect r = w.child->visualRect(alfa); label = QPoint(r.left() + w.child->iconSize().width() + 16, r.center().y()); }
        QTest::mouseClick(vp, Qt::LeftButton, {}, label);
        QTRY_VERIFY(w.child->selectionModel()->isSelected(alfa));
        QTest::qWait(dbl + 150);
        QPointer<View> oldView = w.view;
        QTest::mouseDClick(vp, Qt::LeftButton, {}, label);
        QTRY_VERIFY(QString::fromUtf8(w.window->currentPage()->path().toString().get()).endsWith(QStringLiteral("/Alfa")));
        QTest::qWait(dbl + 300);
        QAbstractItemView* now = w.window->currentPage()->folderView()->childView();
        QVERIFY2(!now->viewport()->findChild<QTextEdit*>() && !now->viewport()->findChild<QLineEdit*>(), "an editor opened after the double click");
        QVERIFY(QFileInfo::exists(QDir(fixture_.path()).filePath(QStringLiteral("Alfa"))));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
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
    RenameEditorTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_renameeditor.moc"
