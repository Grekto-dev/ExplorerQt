// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-2b (address bar + navigation pane + view + command bar). RED first: every slot below failed against the L0 scaffold (state stored, no widgets).
// Measured numbers: .state/p8/w31-ref/open-light/RESUMO.md and round2/{A,D,E,G}/RESUMO.md (cited in docs/fidelity/file-dialog-parts.md).
#include "explorerfdparts.h"

#include "explorerfdcore.h"
#include "explorerstyle_nav.h"

#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/pathbar.h>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QHelpEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPalette>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QToolButton>
#include <QToolTip>
#include <QTreeView>
#include <QtTest>

#include <dlfcn.h>
#include <gio/gio.h>
#include <unistd.h>

#include <atomic>
#include <cstring>
#include <ctime>
#include <functional>
#include <stdexcept>

using namespace Qt::StringLiterals;

// ---- a folder that does not answer (item 37(a) of the build skill) -----------------------------------------------------------------------------
// The test executable defines g_file_query_info (exported: ENABLE_EXPORTS + default visibility, otherwise libfm-qt6.so never binds to it). For a path
// that contains the marker the call waits on a semaphore for at most 3.5 s (a regression shows up as a measured delay, not as a hung CTest) and
// counts how many times the GUI thread was the one waiting. Every other call goes to the real function.
namespace HungFolder {
std::atomic<bool> armed{false};
std::atomic<int> guiCalls{0}, otherCalls{0};
QSemaphore gate;
QThread* guiThread = nullptr;
const char* marker = "fdp-hung";
}

extern "C" __attribute__((visibility("default"))) GFileInfo* g_file_query_info(GFile* file, const char* attributes, GFileQueryInfoFlags flags, GCancellable* cancellable, GError** error) {
    using Fn = GFileInfo* (*)(GFile*, const char*, GFileQueryInfoFlags, GCancellable*, GError**);
    static const Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "g_file_query_info"));
    thread_local bool inside = false;
    if(HungFolder::armed.load() && !inside) {
        inside = true;
        char* path = g_file_get_path(file);
        const bool hung = path && std::strstr(path, HungFolder::marker);
        g_free(path);
        if(hung) {
            if(QThread::currentThread() == HungFolder::guiThread) ++HungFolder::guiCalls; else ++HungFolder::otherCalls;
            HungFolder::gate.tryAcquire(1, 3500);
        }
        inside = false;
    }
    return real(file, attributes, flags, cancellable, error);
}

namespace {

double threadCpuMs() {
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

void touch(const QString& path, int bytes = 0) {
    QFile f(path);
    if(f.open(QIODevice::WriteOnly) && bytes > 0) f.write(QByteArray(bytes, 'x'));
}

struct Fixture {
    QTemporaryDir dir{QDir::tempPath() + u"/fdp-XXXXXX"_s};
    QString path(const QString& rel = {}) const { return rel.isEmpty() ? dir.path() : dir.filePath(rel); }
    void mkdir(const QString& rel) const { QDir().mkpath(path(rel)); }
};

QColor pixelAt(const QImage& img, QPointF logical, qreal dpr) {
    return QColor::fromRgb(img.pixel(qRound(logical.x() * dpr), qRound(logical.y() * dpr)));
}

QString hex(const QColor& c) { return c.name(QColor::HexRgb).toUpper(); }

void setPalette(bool dark) {
    QPalette p = QApplication::palette();
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xff, 0xff, 0xff) : QColor(0, 0, 0));
    p.setColor(QPalette::Base, dark ? QColor(0x19, 0x19, 0x19) : QColor(0xff, 0xff, 0xff));
    p.setColor(QPalette::Text, dark ? QColor(0xff, 0xff, 0xff) : QColor(0, 0, 0));
    QApplication::setPalette(p);
}

}  // namespace

class TstFdParts : public QObject {
    Q_OBJECT
    static QStringList names(const ExplorerFdParts& p) { return p.visibleNames(); }

    // A parts widget of the dialog's default size (704 px = the client of the 706 frame), shown and loaded.
    static void load(ExplorerFdParts& parts, const QString& dir) {
        parts.setDirectory(dir);
        QTRY_VERIFY2_WITH_TIMEOUT(!parts.isLoading(), "folder did not finish loading", 20000);
    }
    static void showAndActivate(ExplorerFdParts& parts, int h = 400) {
        // a parts widget without its children (the L0 scaffold) fails the slot here instead of crashing on a null pointer
        if(!parts.view() || !parts.addressRow() || !parts.commandBar() || !parts.searchBox()) throw std::runtime_error("ExplorerFdParts has no children");
        parts.resize(704, h);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.activateWindow();
    }
    static QTreeView* tree(const ExplorerFdParts& p) { return qobject_cast<QTreeView*>(p.view()->childView()); }

private Q_SLOTS:
    void initTestCase() {
        ExplorerFd::Environment env;
        env.homeDir = QDir::homePath();
        setPalette(false);
        ExplorerFd::setEnvironment(env);
    }
    void cleanup() {
        ExplorerFd::setEnvironment(ExplorerFd::Environment());
        setPalette(false);
    }

    // ---- geometry (MEASURED) ----
    void theSearchBoxDrawsItsMeasuredBorderInsideTheSlot() {   // MEASURED: control 204x36 at (490,40), visible box 202x34 at (491,41) of the frame, border #D9D9D9
        Fixture fx; fx.mkdir(u"sub"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"sub"_s));
        QTest::qWait(100);
        QCOMPARE(parts.searchBox()->geometry(), QRect(704 - 11 - 204 + 1, 10, 202, 34));   // row coordinates: the slot is 1 px around the box
        const QImage img = parts.addressRow()->grab().toImage();   // the strip: the slot's 1 px ring is the strip's colour
        const qreal dpr = img.devicePixelRatio();
        if(dpr != 1.0) QSKIP("exact pixel columns are asserted at DPR 1 only");
        const QColor border(0xd9, 0xd9, 0xd9), strip(0xff, 0xff, 0xff);
        const QRect box = parts.searchBox()->geometry();
        const auto at = [&](int x, int y) { return pixelAt(img, QPointF(x, y), dpr); };
        const int midY = box.top() + box.height() / 2;
        QCOMPARE(at(box.left() - 1, midY), strip);            QCOMPARE(at(box.left(), midY), border);        // left edge: the border is the box's own first pixel column
        QCOMPARE(at(box.right(), midY), border);              QCOMPARE(at(box.right() + 1, midY), strip);    // right edge
        QCOMPARE(at(box.center().x(), box.top() - 1), strip); QCOMPARE(at(box.center().x(), box.top()), border);   // top
        QCOMPARE(at(box.center().x(), box.bottom()), border); QCOMPARE(at(box.center().x(), box.bottom() + 1), strip);   // bottom
        QVERIFY(at(box.left() + 1, midY) != border);          QVERIFY(at(box.center().x(), box.top() + 1) != border);   // 1 px, not thicker
    }

    void stripAndBarsHaveTheMeasuredSizes() {
        Fixture fx; fx.mkdir(u"sub"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"sub"_s));
        QCOMPARE(parts.addressRow()->height(), 55);
        QCOMPARE(parts.pathBar()->size(), QSize(341, 34));                  // 341x34 at 704 px of client
        QCOMPARE(parts.searchBox()->size(), QSize(202, 34));                // the 204x36 control draws a 202x34 box, 1 px inside (see the pixel slot)
        QCOMPARE(parts.commandBar()->height(), 31);
        QTRY_VERIFY(parts.navTree() != nullptr);
        // 154 is the measured width AND the minimum: a label that needs more (pt-BR "Área de Trabalho" pinned, a long bookmark) widens the pane
        QTRY_COMPARE(parts.navPane()->width(), qMax(154, PCManFM::explorerNavWidthFor(parts.navTree())));
        QCOMPARE(parts.backButton()->width() + parts.forwardButton()->width() + parts.recentButton()->width(), 96);   // 96x32 group
        QCOMPARE(parts.upButton()->size(), QSize(36, 36));
        QCOMPARE(parts.organizeButton()->size(), QSize(95, 26));
        QCOMPARE(parts.newFolderButton()->size(), QSize(89, 26));
        QCOMPARE(parts.viewModeButton()->height(), 26);
        // the list starts under the command bar, 160 px from the left (frame x 161), and fills the rest
        const QPoint at = parts.view()->mapTo(&parts, QPoint(0, 0));
        QCOMPARE(at.x(), parts.navPane()->width() + 6);   // 160 at the measured 154 px pane
        QCOMPARE(at.y(), 55 + 31);
        QCOMPARE(parts.view()->width(), 704 - (parts.navPane()->width() + 6));   // 544 at the measured 154 px pane
        // the search box tells where it looks (the folder's name, as the Windows hint)
        QCOMPARE(parts.searchBox()->placeholderText(), u"Pesquisar em sub"_s);
    }
    void theViewModeButtonSitsNearTheRightEdgeButNotOnIt() {
        // The Windows preview-pane and help buttons (not built here) used to leave a 73 px gap; the view-mode button now sits 8 px from the edge
        // (mirrored in RTL), at every width of the dialog.
        for(const auto dir : {Qt::LeftToRight, Qt::RightToLeft}) {
            Fixture fx; fx.mkdir(u"sub"_s);
            ExplorerFdParts parts;
            parts.setLayoutDirection(dir);
            showAndActivate(parts);
            load(parts, fx.path(u"sub"_s));
            for(const int w : {704, 800, 1000}) {
                parts.resize(w, parts.height());
                QTRY_COMPARE(parts.commandBar()->width(), w);
                const QRect r = parts.viewModeButton()->geometry();
                const int gap = dir == Qt::LeftToRight ? parts.commandBar()->width() - (r.x() + r.width()) : r.x();
                QCOMPARE(gap, 8);
                QCOMPARE(r.width(), 55);
            }
        }
    }
    void detailsRowsHeaderAndColumnsAreMeasured() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s), 10); touch(fx.path(u"b.log"_s), 2000);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        QCOMPARE(parts.viewMode(), ExplorerFdParts::ViewMode::Details);
        auto* t = tree(parts);
        QVERIFY(t);
        QCOMPARE(t->header()->height(), 29);                                // 25 px of header + the 4 px before the first row (row item at y148 = header top + 31)
        QCOMPARE(t->header()->sectionSize(0), 272);
        QCOMPARE(t->header()->sectionSize(t->header()->logicalIndex(1)), 144);
        QCOMPARE(t->header()->sectionSize(t->header()->logicalIndex(2)), 120);
        QCOMPARE(t->header()->sectionSize(t->header()->logicalIndex(3)), 80);
        // Windows order: Name, Date modified, Type, Size (the labels come from the translated model; here the logical columns)
        QCOMPARE(t->header()->logicalIndex(0), int(Fm::FolderModel::ColumnFileName));
        QCOMPARE(t->header()->logicalIndex(1), int(Fm::FolderModel::ColumnFileMTime));
        QCOMPARE(t->header()->logicalIndex(2), int(Fm::FolderModel::ColumnFileType));
        QCOMPARE(t->header()->logicalIndex(3), int(Fm::FolderModel::ColumnFileSize));
        for(int logical : {int(Fm::FolderModel::ColumnFileCrTime), int(Fm::FolderModel::ColumnFileDTime), int(Fm::FolderModel::ColumnFileOwner), int(Fm::FolderModel::ColumnFileGroup)})
            QVERIFY(t->header()->isSectionHidden(logical));
        // rows 28 px apart, from the first row on (the uniform-height cache must not be -1)
        QTRY_COMPARE(t->model()->rowCount(), 3);
        const QRect r0 = t->visualRect(t->model()->index(0, 0)), r1 = t->visualRect(t->model()->index(1, 0));
        QCOMPARE(r0.height(), 28);
        QCOMPARE(r1.top() - r0.top(), 28);
        QVERIFY(!t->isHeaderHidden());
        // folders first, as the Windows list
        QCOMPARE(names(parts), (QStringList{u"pasta"_s, u"a.txt"_s, u"b.log"_s}));
    }

    // ---- colours of the rows (MEASURED: round2/G dark, open-light light) ----
    void selectionHoverAndFocusColoursLightAndDark_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void selectionHoverAndFocusColoursLightAndDark() {
        QFETCH(bool, dark);
        setPalette(dark);
        Fixture fx; fx.mkdir(u"pasta1"_s); fx.mkdir(u"pasta2"_s); fx.mkdir(u"pasta3"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        QVERIFY(parts.view()->dark() == dark);
        auto* t = tree(parts);
        QTRY_COMPARE(t->model()->rowCount(), 3);
        const qreal dpr = t->devicePixelRatioF();
        qInfo("colours at DPR %.2f", dpr);
        const QModelIndex i0 = t->model()->index(0, 0), i2 = t->model()->index(2, 0);
        const int x = 405;                                                  // right of the date text of a folder row (Data column 272..416): only the plate
        auto sample = [&](const QModelIndex& idx, int px, int dy) { return pixelAt(t->viewport()->grab().toImage(), QPointF(px, t->visualRect(idx).top() + dy), dpr); };
        const QColor base = dark ? QColor(0x19, 0x19, 0x19) : QColor(0xff, 0xff, 0xff);
        QCOMPARE(hex(sample(i0, 20, 14)), hex(base));                       // nothing selected, nothing hovered: the list's own colour

        // selected WITH focus
        t->setFocus(Qt::OtherFocusReason);
        QTRY_VERIFY(t->hasFocus());
        t->selectionModel()->setCurrentIndex(i0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QCoreApplication::processEvents();
        const QString focusFill = dark ? u"#505050"_s : u"#CCE8FF"_s;
        const QString focusBorder = dark ? u"#C3C3C3"_s : u"#0078D4"_s;
        QCOMPARE(hex(sample(i0, x, 14)), focusFill);
        QCOMPARE(hex(sample(i0, 0, 14)), focusBorder);                      // the 1 px contour on the plate's left edge
        QCOMPARE(hex(sample(i0, x, 2)), focusBorder);                       // ... and its top edge (the plate is 24 px of the 28 px row: inset 2)
        QCOMPARE(hex(sample(i0, x, 0)), hex(base));                         // the 2 px between the rows stay background

        // selected WITHOUT focus (the focus goes to another widget): dark #333333 with no contour; light keeps the selection blue
        parts.searchBox()->setFocus(Qt::OtherFocusReason);
        QTRY_VERIFY(!t->hasFocus());
        QCoreApplication::processEvents();
        const QString blurFill = dark ? u"#333333"_s : u"#CCE8FF"_s;
        QCOMPARE(hex(sample(i0, x, 14)), blurFill);
        if(dark) QCOMPARE(hex(sample(i0, 0, 14)), blurFill);                // no contour at all
        else QCOMPARE(hex(sample(i0, 0, 14)), u"#0078D4"_s);

        // hover of ANOTHER row: light #E5F3FF (round 1); dark: the main window's measured #4D4D4D
        t->selectionModel()->clearSelection();
        QTest::mouseMove(t->viewport(), QPoint(3, 3));                      // (a move to the same global point as the last test is dropped)
        QTest::mouseMove(t->viewport(), QPoint(x, t->visualRect(i2).top() + 14));
        QTRY_COMPARE(parts.view()->hoverRow(), 2);
        QCoreApplication::processEvents();
        QCOMPARE(hex(sample(i2, x, 14)), dark ? u"#4D4D4D"_s : u"#E5F3FF"_s);
        QCOMPARE(hex(sample(i0, x, 14)), hex(base));
    }

    // ---- navigation ----
    void backForwardUpFollowTheHistoryAndTheirTooltipsAreTheMeasuredOnes() {
        Fixture fx; fx.mkdir(u"w31r2-fixtures/Documentos"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        const QString a = fx.path(u"w31r2-fixtures"_s), b = fx.path(u"w31r2-fixtures/Documentos"_s);
        QSignalSpy changed(&parts, &ExplorerFdParts::directoryChanged);
        load(parts, a);
        QVERIFY(!parts.canGoBack());
        QVERIFY(!parts.backButton()->isEnabled());                          // MEASURED: Back disabled at the opening
        QVERIFY(!parts.forwardButton()->isEnabled());
        QVERIFY(parts.upButton()->isEnabled());
        QCOMPARE(parts.recentButton()->toolTip(), u"Locais recentes"_s);
        QCOMPARE(parts.forwardButton()->toolTip(), u"Avançar (Alt + Seta para a Direita)"_s);
        QCOMPARE(parts.upButton()->toolTip(), u"Até \"%1\" (Alt + Seta para Cima)"_s.arg(QFileInfo(fx.path()).fileName()));
        load(parts, b);
        QCOMPARE(parts.directory(), b);
        QVERIFY(parts.canGoBack());
        QVERIFY(parts.backButton()->isEnabled());
        QCOMPARE(parts.backButton()->toolTip(), u"Voltar para w31r2-fixtures (Alt + Seta para a Esquerda)"_s);
        QCOMPARE(parts.upButton()->toolTip(), u"Até \"w31r2-fixtures\" (Alt + Seta para Cima)"_s);
        QCOMPARE(parts.backHistory(), QStringList{a});
        parts.backButton()->click();
        QTRY_COMPARE(parts.directory(), a);
        QVERIFY(parts.canGoForward());
        QVERIFY(parts.forwardButton()->isEnabled());
        parts.forwardButton()->click();
        QTRY_COMPARE(parts.directory(), b);
        parts.upButton()->click();
        QTRY_COMPARE(parts.directory(), a);
        // a new navigation after going back drops the forward history
        parts.backButton()->click();
        QTRY_COMPARE(parts.directory(), b);
        load(parts, fx.path());
        QVERIFY(!parts.canGoForward());
        QVERIFY(changed.count() >= 4);
        // Alt+Left from the view
        tree(parts)->setFocus();
        QTest::keyClick(tree(parts), Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(parts.directory(), b);
    }
    void upIsDisabledAtTheRoot() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, u"/"_s);
        QVERIFY(!parts.canGoUp());
        QVERIFY(!parts.upButton()->isEnabled());
    }
    void tooltipsWithHostileNamesAreShownAsPlainText() {
        Fixture fx; fx.mkdir(u"<b>x&amp;/sub"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"<b>x&amp;/sub"_s));
        QCOMPARE(parts.upButton()->toolTip(), u"Até \"<b>x&amp;\" (Alt + Seta para Cima)"_s);   // the text is kept as plain text...
        QToolTip::hideText();
        QHelpEvent help(QEvent::ToolTip, QPoint(5, 5), parts.upButton()->mapToGlobal(QPoint(5, 5)));
        QApplication::sendEvent(parts.upButton(), &help);
        QTRY_VERIFY(QToolTip::isVisible());
        QString visible;
        for(QWidget* w : QApplication::topLevelWidgets()) if(w->inherits("QTipLabel")) visible = static_cast<QLabel*>(w)->text();
        QVERIFY2(visible.contains(u"&lt;b&gt;x"_s), qPrintable(visible));   // ... and escaped for the rich-text tip: "<b>x" is never markup
        QToolTip::hideText();
    }
    void addressBarEditedByHandIsReported() {
        Fixture fx; fx.mkdir(u"alvo"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        QSignalSpy edited(&parts, &ExplorerFdParts::currentPathEdited);
        // Windows: a click on the empty part of the box / F4 puts the full path in a field with the text selected
        parts.pathBar()->openEditor();
        auto* edit = parts.pathBar()->findChild<QLineEdit*>();
        QVERIFY(edit);
        QTRY_COMPARE(edit->text(), fx.path());
        QCOMPARE(edit->selectedText(), fx.path());
        edit->setText(fx.path(u"alvo"_s));
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_COMPARE(parts.directory(), fx.path(u"alvo"_s));
        QCOMPARE(edited.count(), 1);
        QCOMPARE(edited.first().first().toString(), fx.path(u"alvo"_s));
    }

    // ---- filter / search / empty messages ----
    void nameFilterShowsMatchingFilesAndAllFolders() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s)); touch(fx.path(u"B.TXT"_s)); touch(fx.path(u"c.log"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        QCOMPARE(parts.itemCount(), 4);
        const auto filters = ExplorerFd::parseNameFilters({u"Documentos de Texto (*.txt)"_s}, false);
        QVERIFY(!filters.isEmpty());
        parts.setNameFilter(filters.value(0));
        QTRY_COMPARE(names(parts), (QStringList{u"pasta"_s, u"a.txt"_s, u"B.TXT"_s}));
        parts.setNameFilter(ExplorerFd::NameFilter());                      // empty = everything again
        QTRY_COMPARE(parts.itemCount(), 4);
    }
    void showOnlyDirsHidesFiles() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        parts.setShowOnlyDirs(true);
        QVERIFY(parts.showOnlyDirs());
        QTRY_COMPARE(names(parts), QStringList{u"pasta"_s});
        parts.setShowOnlyDirs(false);
        QTRY_COMPARE(parts.itemCount(), 2);
    }
    void searchFiltersTheCurrentFolderBySubstringWithoutRecursion() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"relatorio.txt"_s)); touch(fx.path(u"RELATO.md"_s)); touch(fx.path(u"nota.txt"_s));
        touch(fx.path(u"pasta/relatorio-fundo.txt"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        parts.searchBox()->setText(u"relat"_s);
        QTRY_COMPARE(parts.searchText(), u"relat"_s);
        QTRY_COMPARE(names(parts), (QStringList{u"RELATO.md"_s, u"relatorio.txt"_s}));   // case-insensitive; the file inside pasta/ is NOT found
        QCOMPARE(parts.emptyText(), QString());
        parts.setSearchText(u"zzz"_s);
        QTRY_COMPARE(parts.itemCount(), 0);
        QCOMPARE(parts.emptyText(), u"Nenhum item corresponde à pesquisa."_s);   // MEASURED (round2/E, behaviors 5)
        parts.setSearchText(QString());
        QTRY_COMPARE(parts.itemCount(), 4);
        QCOMPARE(parts.searchBox()->text(), QString());
    }
    void emptyFolderAndUnreadableFolderSayWhy() {
        Fixture fx; fx.mkdir(u"vazia"_s); fx.mkdir(u"fechada"_s); touch(fx.path(u"fechada/x"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"vazia"_s));
        QTRY_COMPARE(parts.emptyText(), u"Esta pasta está vazia."_s);        // INFERRED (the measured text was lost in the VM session)
        const QString closed = fx.path(u"fechada"_s);
        QVERIFY(QFile::setPermissions(closed, QFileDevice::Permissions()));
        struct Restore { QString p; ~Restore() { QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); } } restore{closed};
        if(::access(closed.toLocal8Bit().constData(), R_OK) == 0) QSKIP("running with permissions that ignore the mode (root)");
        load(parts, closed);
        QTRY_COMPARE(parts.emptyText(), u"Você não tem permissão para acessar esta pasta."_s);   // INFERRED
    }

    // ---- ordering ----
    void headerClickSortsWithAnArrowAndFoldersStayFirst() {
        Fixture fx; fx.mkdir(u"zdir"_s); touch(fx.path(u"b.txt"_s), 3000); touch(fx.path(u"a.txt"_s), 1000); touch(fx.path(u"c.txt"_s), 2000);
        ExplorerFdParts parts;
        showAndActivate(parts);
        parts.resize(900, 400);                                              // wide enough for the 4th column (Size is beyond 544 px)
        load(parts, fx.path());
        auto* t = tree(parts);
        QTRY_COMPARE(t->model()->rowCount(), 4);
        QHeaderView* h = t->header();
        const auto clickSection = [&](int logical) {
            QTest::mouseClick(h->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(h->sectionViewportPosition(logical) + h->sectionSize(logical) / 2, 10));
        };
        clickSection(0);   // Name
        QTRY_COMPARE(h->sortIndicatorSection(), 0);
        QVERIFY(h->isSortIndicatorShown());                                  // the arrow (the content style draws it centred on the section)
        const Qt::SortOrder first = h->sortIndicatorOrder();
        const QStringList ascending = names(parts);
        QCOMPARE(ascending.first(), u"zdir"_s);                              // folders first
        clickSection(0);
        QTRY_VERIFY(h->sortIndicatorOrder() != first);
        const QStringList reversed = names(parts);
        QCOMPARE(reversed.mid(1), (QStringList{ascending.at(3), ascending.at(2), ascending.at(1)}));
        // Size
        const int sizeLogical = h->logicalIndex(3);
        clickSection(sizeLogical);
        QTRY_COMPARE(h->sortIndicatorSection(), sizeLogical);
        const QStringList bySize = names(parts);
        const int ia = bySize.indexOf(u"a.txt"_s), ib = bySize.indexOf(u"b.txt"_s), ic = bySize.indexOf(u"c.txt"_s);
        QVERIFY2((ia < ic && ic < ib) || (ib < ic && ic < ia), qPrintable(bySize.join(u'|')));   // 1000 < 2000 < 3000 in one direction or the other
    }

    // ---- command bar: Organizar, modos, Nova pasta ----
    void organizeMenuHasTheMeasuredItemsInOrderAndStates() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        auto* t = tree(parts);
        QTRY_COMPARE(t->model()->rowCount(), 2);
        QMenu* menu = parts.organizeMenu();
        QVERIFY(menu);
        QStringList order;
        for(QAction* a : menu->actions()) order << (a->isSeparator() ? u"-"_s : a->text().remove(u'&'));
        QCOMPARE(order, (QStringList{u"Recortar"_s, u"Copiar"_s, u"Colar"_s, u"Desfazer"_s, u"Refazer"_s, u"-"_s, u"Selecionar tudo"_s, u"-"_s, u"Layout"_s, u"Opções"_s,
                                     u"-"_s, u"Excluir"_s, u"Renomear"_s, u"Remover propriedades"_s, u"Propriedades"_s, u"-"_s, u"Fechar"_s}));
        const auto state = [&](const QString& text) {
            for(QAction* a : menu->actions()) if(a->text().remove(u'&') == text) return a->isEnabled();
            return false;
        };
        const auto stateLine = [&] {
            QStringList s;
            for(const QString& n : {u"Recortar"_s, u"Copiar"_s, u"Colar"_s, u"Desfazer"_s, u"Refazer"_s, u"Layout"_s, u"Excluir"_s, u"Renomear"_s, u"Propriedades"_s, u"Fechar"_s})
                s << (state(n) ? u"1"_s : u"0"_s);
            return s.join(QString());
        };
        const auto pick = [&](const QModelIndex& idx) {
            t->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            QCoreApplication::processEvents();
            Q_EMIT menu->aboutToShow();   // the menu refreshes its states when it opens
        };
        t->selectionModel()->clearSelection();
        QCoreApplication::processEvents();
        Q_EMIT menu->aboutToShow();
        //                       Rec Cop Col Des Ref Lay Exc Ren Pro Fec          (round2/A table: nothing selected / file / folder)
        QCOMPARE(stateLine(), u"0000010010"_s);
        pick(t->model()->index(1, 0));    // a.txt
        QCOMPARE(stateLine(), u"1100011110"_s);
        pick(t->model()->index(0, 0));    // pasta
        QCOMPARE(stateLine(), u"1100011110"_s);
        QVERIFY(!state(u"Opções"_s));
        QVERIFY(!state(u"Remover propriedades"_s));                          // not built (documented divergence for a file)
        // read-only dialogs: no rename / delete / cut / paste
        parts.setReadOnly(true);
        Q_EMIT menu->aboutToShow();
        QVERIFY(!state(u"Excluir"_s));
        QVERIFY(!state(u"Renomear"_s));
        QVERIFY(!state(u"Recortar"_s));
        QVERIFY(state(u"Copiar"_s));
        QVERIFY(!parts.newFolderButton()->isEnabled());
    }
    void viewModesSwitchAndKeepTheMeasuredColumnsInDetails() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        QStringList entries;
        for(QAction* a : parts.viewMenu()->actions()) if(!a->isSeparator()) entries << a->text().remove(u'&');
        QVERIFY2(entries.contains(u"Detalhes"_s) && entries.contains(u"Lista"_s) && entries.contains(u"Ícones médios"_s), qPrintable(entries.join(u'|')));
        parts.setViewMode(ExplorerFdParts::ViewMode::List);
        QCOMPARE(parts.viewMode(), ExplorerFdParts::ViewMode::List);
        QCOMPARE(parts.view()->viewMode(), Fm::FolderView::CompactMode);
        QTRY_COMPARE(names(parts), (QStringList{u"pasta"_s, u"a.txt"_s}));
        parts.setViewMode(ExplorerFdParts::ViewMode::Icons);
        QCOMPARE(parts.view()->viewMode(), Fm::FolderView::IconMode);
        QVERIFY(!parts.view()->childView()->dragEnabled());
        QVERIFY(!parts.view()->childView()->acceptDrops());
        parts.setViewMode(ExplorerFdParts::ViewMode::Details);
        QVERIFY(tree(parts));
        QCOMPARE(tree(parts)->header()->sectionSize(0), 272);                // the columns came back
        QCOMPARE(tree(parts)->visualRect(tree(parts)->model()->index(0, 0)).height(), 28);
    }
    // libfm deletes the child view (and everything parented to its viewport) when the mode crosses list <-> tree: the empty message survives that
    void theEmptyMessageSurvivesEveryModeSwitch() {
        Fixture fx; fx.mkdir(u"vazia"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"vazia"_s));
        const auto shown = [&parts] {
            auto* label = parts.view()->childView()->viewport()->findChild<QLabel*>(u"explorerFdEmptyLabel"_s);
            return label && label->isVisibleTo(parts.view()->childView()->viewport()) && label->text() == u"Esta pasta está vazia."_s;
        };
        QTRY_VERIFY(shown());
        for(const auto mode : {ExplorerFdParts::ViewMode::Icons, ExplorerFdParts::ViewMode::List, ExplorerFdParts::ViewMode::Details, ExplorerFdParts::ViewMode::List, ExplorerFdParts::ViewMode::Icons, ExplorerFdParts::ViewMode::Details}) {
            parts.setViewMode(mode);
            QTRY_VERIFY(shown());
        }
    }

    void newFolderUsesTheMeasuredNameAndEditsInline() {
        Fixture fx;
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        const QString first = parts.createNewFolder();
        QCOMPARE(first, fx.path(u"Nova pasta"_s));
        QVERIFY(QFileInfo(first).isDir());
        // the editor opens by itself with the whole name selected (MEASURED: UIRenameTextElement "Nova pasta", name selected)
        QLineEdit* editor = nullptr;
        QTRY_VERIFY((editor = parts.view()->childView()->viewport()->findChild<QLineEdit*>()) != nullptr);
        QCOMPARE(editor->text(), u"Nova pasta"_s);
        QCOMPARE(editor->selectedText(), u"Nova pasta"_s);
        QTest::keyClick(editor, Qt::Key_Escape);
        QCOMPARE(parts.createNewFolder(), fx.path(u"Nova pasta (2)"_s));
        QTRY_COMPARE(parts.selection(), QStringList{fx.path(u"Nova pasta (2)"_s)});
        // type a name + Enter renames it on disk
        QTRY_VERIFY((editor = parts.view()->childView()->viewport()->findChild<QLineEdit*>()) != nullptr);
        editor->setText(u"w31-tmp"_s);
        QTest::keyClick(editor, Qt::Key_Return);
        QTRY_VERIFY(QFileInfo(fx.path(u"w31-tmp"_s)).isDir());
        QVERIFY(!QFileInfo::exists(fx.path(u"Nova pasta (2)"_s)));
    }
    void newFolderRefusesReadOnlyAndRemoteDialogs() {
        Fixture fx;
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        parts.setReadOnly(true);
        QCOMPARE(parts.createNewFolder(), QString());
        QVERIFY(!QFileInfo::exists(fx.path(u"Nova pasta"_s)));
        parts.setReadOnly(false);
        ExplorerFd::Environment env;
        const QString root = fx.path();
        env.isRemoteMount = [root](const QString& p) { return p.startsWith(root); };
        ExplorerFd::setEnvironment(env);
        QCOMPARE(parts.createNewFolder(), QString());
        QVERIFY(!QFileInfo::exists(fx.path(u"Nova pasta"_s)));
    }

    // ---- navigation pane ----
    void navigationPaneListsThePlacesWithoutDragsOrDrops() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTreeView* nav = parts.navTree();
        QTRY_VERIFY(parts.navTree() != nullptr);
        // 154 is the measured width AND the minimum: a label that needs more (pt-BR "Área de Trabalho" pinned, a long bookmark) widens the pane
        QTRY_COMPARE(parts.navPane()->width(), qMax(154, PCManFM::explorerNavWidthFor(parts.navTree())));
        QVERIFY(!nav->acceptDrops());
        QVERIFY(!nav->dragEnabled());
        QStringList labels;
        std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& p) {
            for(int r = 0; r < nav->model()->rowCount(p); ++r) {
                const QModelIndex i = nav->model()->index(r, 0, p);
                labels << i.data(Qt::DisplayRole).toString();
                walk(i);
            }
        };
        walk(QModelIndex());
        QVERIFY2(labels.contains(u"Início"_s), qPrintable(labels.join(u'|')));
        QVERIFY2(labels.contains(u"Este Computador"_s), qPrintable(labels.join(u'|')));
        QVERIFY(labels.indexOf(u"Início"_s) < labels.indexOf(u"Este Computador"_s));
        Fixture fx;
        parts.setDirectory(fx.path(QString()));
        QTRY_VERIFY(!parts.isLoading());
        // a right click offers what changes the pane, nothing that opens a window or touches a folder (every row: tst_fdnavsync)
        QContextMenuEvent ev(QContextMenuEvent::Mouse, QPoint(20, 20), nav->viewport()->mapToGlobal(QPoint(20, 20)));
        QApplication::sendEvent(nav->viewport(), &ev);
        QStringList offered;
        if(auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
            for(QAction* a : menu->actions()) offered << (a->isSeparator() ? u"-"_s : a->text().remove(u'&'));
            menu->close();
        }
        QCOMPARE(offered, (QStringList{u"Expandir"_s, u"-"_s, u"Fixar pasta atual em Acesso rápido"_s}));
    }
    // No label of the pane is cut: the delegate's tooltip appears only for an ELIDED label (the nav tree's own rule), so a help event over every
    // row must show nothing. The pane widens for the longest label (pinned rows keep room for their pin, children for their indent), also with the
    // Portuguese labels of the pt-BR source ("Área de Trabalho", "Este Computador") and with a long user bookmark name.
    void noLabelOfTheNavigationPaneIsElided() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTreeView* nav = parts.navTree();
        auto* model = qobject_cast<QStandardItemModel*>(nav->model());
        QVERIFY(model);
        const auto cut = [&](const QString& why) {
            QStringList cutRows;
            std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& p) {
                for(int r = 0; r < model->rowCount(p); ++r) {
                    const QModelIndex i = model->index(r, 0, p);
                    nav->scrollTo(i);
                    const QRect rc = nav->visualRect(i);
                    if(rc.isValid() && !rc.isEmpty()) {
                        QToolTip::hideText();
                        QHelpEvent he(QEvent::ToolTip, rc.center(), nav->viewport()->mapToGlobal(rc.center()));
                        QApplication::sendEvent(nav->viewport(), &he);
                        if(QToolTip::isVisible() && QToolTip::text() == i.data(Qt::DisplayRole).toString()) cutRows << i.data(Qt::DisplayRole).toString();
                        QToolTip::hideText();
                    }
                    walk(i);
                }
            };
            walk(QModelIndex());
            QVERIFY2(cutRows.isEmpty(), qPrintable(why + u": "_s + cutRows.join(u'|')));
        };
        nav->expandAll();
        QTest::qWait(80);   // the pane widens for the children one turn after they show
        cut(u"the places of the pt-BR source"_s);
        // a long label on a pinned row and on a child row
        for(int r = 0; r < model->rowCount(); ++r)
            if(model->item(r)->data(Qt::UserRole + 101).toBool()) { model->item(r)->setText(u"Uma pasta fixada de nome bastante longo"_s); break; }
        parts.resize(704, 400);
        QTest::qWait(80);
        nav->expandAll();
        QTest::qWait(80);
        cut(u"a long pinned label"_s);
    }
    // FD-10: the owner widens the window by what the pane needs beyond the measured 154 px, so the parts report that extra and announce each change
    void thePartsReportHowMuchWiderThePaneIsThanMeasured() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTRY_COMPARE(parts.navExtraWidth(), parts.navPane()->width() - 154);
        QVERIFY(parts.navExtraWidth() >= 0);
        auto* model = qobject_cast<QStandardItemModel*>(parts.navTree()->model());
        QVERIFY(model);
        QSignalSpy spy(&parts, &ExplorerFdParts::navExtraWidthChanged);
        const int before = parts.navExtraWidth();
        for(int r = 0; r < model->rowCount(); ++r)
            if(model->item(r)->data(Qt::UserRole + 101).toBool()) { model->item(r)->setText(u"Uma pasta fixada de nome muito, muito mais longo que o painel"_s); break; }
        QTRY_VERIFY(!spy.isEmpty());
        QVERIFY(parts.navExtraWidth() > before);
        QCOMPARE(spy.last().at(0).toInt(), parts.navExtraWidth());
        QCOMPARE(parts.navPane()->width() - 154, parts.navExtraWidth());
        parts.setNavigationPaneVisible(false);
        QCOMPARE(parts.navExtraWidth(), 0);
        parts.setNavigationPaneVisible(true);
        QVERIFY(parts.navExtraWidth() > before);
    }
    void navigationPaneItemNavigatesTheList() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTreeView* nav = parts.navTree();
        QSignalSpy changed(&parts, &ExplorerFdParts::directoryChanged);
        // the first row is "Início" = the home folder
        QModelIndex home;
        for(int r = 0; r < nav->model()->rowCount(); ++r) if(nav->model()->index(r, 0).data().toString() == u"Início"_s) home = nav->model()->index(r, 0);
        QVERIFY(home.isValid());
        Q_EMIT nav->clicked(home);
        QTRY_VERIFY(changed.count() >= 1);
        QCOMPARE(QDir::cleanPath(parts.directory()), QDir::cleanPath(QDir::homePath()));
    }

    // ---- what the view does NOT do (security) ----
    void noContextMenuNoDragNoLauncher() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        auto* child = parts.view()->childView();
        QVERIFY(!child->dragEnabled());
        QVERIFY(!child->acceptDrops());
        QVERIFY(!child->viewport()->acceptDrops());
        QVERIFY(!parts.view()->acceptDrops());
        QVERIFY(parts.view()->fileLauncher() == nullptr);
        // a right click on an item: no popup, no libfm menu
        QContextMenuEvent ev(QContextMenuEvent::Mouse, QPoint(20, 14), child->viewport()->mapToGlobal(QPoint(20, 14)));
        QApplication::sendEvent(child->viewport(), &ev);
        QApplication::sendEvent(parts.view(), &ev);
        QVERIFY(QApplication::activePopupWidget() == nullptr);
        // a file dragged IN is refused
        QMimeData mime; mime.setUrls({QUrl::fromLocalFile(fx.path(u"a.txt"_s))});
        QDragEnterEvent enter(QPoint(20, 14), Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(child->viewport(), &enter);
        QVERIFY(!enter.isAccepted() || enter.dropAction() == Qt::IgnoreAction);
    }
    void activationIsReportedAndFoldersAreEntered() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        auto* t = tree(parts);
        QTRY_COMPARE(t->model()->rowCount(), 2);
        QSignalSpy activated(&parts, &ExplorerFdParts::activated);
        t->setFocus();
        t->selectionModel()->setCurrentIndex(t->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::keyClick(t, Qt::Key_Return);
        QTRY_COMPARE(activated.count(), 1);
        QCOMPARE(activated.first().at(0).toString(), fx.path(u"a.txt"_s));
        QCOMPARE(activated.first().at(1).toBool(), false);
        QCOMPARE(parts.directory(), fx.path());                             // a file: the view stays where it was, nothing is launched
        t->selectionModel()->setCurrentIndex(t->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::keyClick(t, Qt::Key_Return);
        QTRY_COMPARE(activated.count(), 2);
        QCOMPARE(activated.last().at(0).toString(), fx.path(u"pasta"_s));
        QCOMPARE(activated.last().at(1).toBool(), true);
        QTRY_COMPARE(parts.directory(), fx.path(u"pasta"_s));               // a folder: entered (the owner may also react to `activated`)
    }
    void selectionIsAbsoluteAndMultiSelectionIsOptIn() {
        Fixture fx; touch(fx.path(u"a.txt"_s)); touch(fx.path(u"b.txt"_s)); touch(fx.path(u"c.txt"_s));
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        auto* t = tree(parts);
        QTRY_COMPARE(t->model()->rowCount(), 3);
        QCOMPARE(t->selectionMode(), QAbstractItemView::SingleSelection);
        QSignalSpy sel(&parts, &ExplorerFdParts::selectionChanged);
        t->selectionModel()->setCurrentIndex(t->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_VERIFY(sel.count() >= 1);
        QCOMPARE(parts.selection(), QStringList{fx.path(u"b.txt"_s)});
        parts.setMultiSelection(true);
        QCOMPARE(tree(parts)->selectionMode(), QAbstractItemView::ExtendedSelection);
        tree(parts)->selectAll();
        QTRY_COMPARE(parts.selection().size(), 3);
    }


    // ---- a folder that hangs (§6.5): the GUI thread is never the one that waits ----
    void aFolderThatDoesNotAnswerNeverBlocksTheGuiThread() {
        Fixture fx; fx.mkdir(u"fdp-hung-pasta/sub"_s); fx.mkdir(u"ok"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"ok"_s));
        HungFolder::guiThread = QThread::currentThread();
        HungFolder::guiCalls = 0; HungFolder::otherCalls = 0;
        while(HungFolder::gate.tryAcquire()) {}
        HungFolder::armed = true;
        struct Disarm { ~Disarm() { HungFolder::armed = false; HungFolder::gate.release(100); } } disarm;
        // wall time of the GUI thread across the navigation + one second of event loop; a stat on the GUI thread would sit here for 3.5 s
        double lastCpu = threadCpuMs(), maxSlice = 0;
        QTimer beat; beat.setInterval(5);
        QObject::connect(&beat, &QTimer::timeout, &beat, [&] { const double now = threadCpuMs(); maxSlice = qMax(maxSlice, now - lastCpu); lastCpu = now; });
        beat.start();
        QElapsedTimer clock; clock.start();
        parts.setDirectory(fx.path(u"fdp-hung-pasta"_s));
        qint64 beats = 0;
        QTimer count; count.setInterval(10);
        QObject::connect(&count, &QTimer::timeout, &count, [&] { ++beats; });
        count.start();
        QTest::qWait(1000);
        const qint64 wall = clock.elapsed();
        QVERIFY2(HungFolder::otherCalls.load() > 0, "the hook never saw the folder: it is not bound to libfm's calls");   // libfm did ask the hung folder...
        QCOMPARE(HungFolder::guiCalls.load(), 0);                           // ... from a worker, never from the GUI thread
        QVERIFY2(wall < 2500, qPrintable(u"GUI thread was held %1 ms"_s.arg(wall)));
        QVERIFY2(beats >= 30, qPrintable(u"the event loop ticked only %1 times in 1 s"_s.arg(beats)));   // 10 ms timer: ~100 expected
        QCOMPARE(parts.directory(), fx.path(u"fdp-hung-pasta"_s));          // the bar already shows where we are going
        QVERIFY(parts.isLoading());                                         // ... and says it is still loading
        QVERIFY(parts.backButton()->isEnabled());                           // Back works while the folder hangs
        parts.backButton()->click();
        QTRY_COMPARE(parts.directory(), fx.path(u"ok"_s));
        qInfo("hung folder: gui calls %d, worker calls %d, longest GUI slice %.0f ms", HungFolder::guiCalls.load(), HungFolder::otherCalls.load(), maxSlice);
    }
    void remotePlacesAreRefusedWithoutTouchingThem() {
        Fixture fx; fx.mkdir(u"ok"_s); fx.mkdir(u"remoto/sub"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"ok"_s));
        ExplorerFd::Environment env;
        const QString remote = fx.path(u"remoto"_s);
        env.isRemoteMount = [remote](const QString& p) { return p.startsWith(remote); };
        ExplorerFd::setEnvironment(env);
        parts.setDirectory(fx.path(u"remoto/sub"_s));
        QCOMPARE(parts.directory(), fx.path(u"ok"_s));                      // refused: nothing was opened, the list is the old one
        QVERIFY(!parts.canGoBack());
        // an address typed by hand that is not a local folder never navigates either
        parts.pathBar()->openEditor();
        auto* edit = parts.pathBar()->findChild<QLineEdit*>();
        QVERIFY(edit);
        edit->setText(u"sftp://host.invalid/x"_s);
        QTest::keyClick(edit, Qt::Key_Return);
        QTest::qWait(100);
        QCOMPARE(parts.directory(), fx.path(u"ok"_s));
    }

    // ---- keyboard: Tab inside the parts (MEASURED round2/F): Up -> address crumbs -> search -> commands -> navigation pane -> list ----
    void tabOrderInsideThePartsIsTheMeasuredOne() {
        Fixture fx; fx.mkdir(u"a/b"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path(u"a/b"_s));
        QTRY_VERIFY(parts.navTree() != nullptr);
        const auto chain = [&parts] {
            QList<QWidget*> out;
            QWidget* start = parts.upButton();
            QWidget* w = start;
            do {
                if(w->isVisibleTo(&parts) && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus) && parts.isAncestorOf(w)) out << w;
                w = w->nextInFocusChain();
            } while(w != start && out.size() < 100);
            return out;
        };
        const auto check = [&](const QString& when) {
            const QList<QWidget*> c = chain();
            QVERIFY2(c.size() >= 8, qPrintable(when));
            QCOMPARE(c.first(), static_cast<QWidget*>(parts.upButton()));
            QVERIFY2(!c.contains(parts.backButton()) && !c.contains(parts.forwardButton()) && !c.contains(parts.recentButton()), qPrintable(when));
            const int search = int(c.indexOf(parts.searchBox())), organize = int(c.indexOf(parts.organizeButton())), nav = int(c.indexOf(parts.navTree())),
                      list = int(c.indexOf(parts.view()->childView())), view = int(c.indexOf(parts.viewModeButton())), nf = int(c.indexOf(parts.newFolderButton()));
            QVERIFY2(search > 1, qPrintable(when));                          // the address crumbs sit between Up and the search box
            for(int i = 1; i < search; ++i) QVERIFY2(parts.pathBar()->isAncestorOf(c.at(i)), qPrintable(when));
            QVERIFY2(search < organize && organize < nf && nf < view && view < nav && nav < list, qPrintable(when + u": "_s + QString::number(search) + u","_s + QString::number(organize) + u","_s + QString::number(nav) + u","_s + QString::number(list)));
            QCOMPARE(c.last(), static_cast<QWidget*>(parts.view()->childView()));   // the list is the last stop
        };
        check(u"after loading"_s);
        parts.setViewMode(ExplorerFdParts::ViewMode::List);                  // libfm made a new child view
        QTest::qWait(100);                                                   // (shown by the next layout pass)
        check(u"after the mode switch"_s);
        parts.setViewMode(ExplorerFdParts::ViewMode::Details);
        QTest::qWait(100);
        parts.goUp();                                                        // the crumbs were rebuilt
        QTRY_COMPARE(parts.directory(), fx.path(u"a"_s));
        QTest::qWait(100);
        check(u"after navigating"_s);
    }

    // ---- live theme: a switch of the application palette repaints every part (the sheet first, the palette second, one turn later) ----
    void liveThemeSwitchEqualsAWindowOpenedAfterIt() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s));
        const auto strips = [](ExplorerFdParts& p) {
            const QImage row = p.addressRow()->grab().toImage(), cmd = p.commandBar()->grab().toImage(), list = tree(p)->viewport()->grab().toImage();
            const qreal dpr = row.devicePixelRatio();
            return QList<QColor>{pixelAt(row, QPointF(130, 2), dpr), pixelAt(cmd, QPointF(300, 15), dpr), pixelAt(list, QPointF(300, 100), dpr)};
        };
        QList<QColor> live;
        {
            setPalette(false);
            ExplorerFdParts parts;
            showAndActivate(parts);
            load(parts, fx.path());
            QTRY_COMPARE(tree(parts)->model()->rowCount(), 2);
            QCOMPARE(hex(strips(parts).at(0)), u"#FFFFFF"_s);
            setPalette(true);
            QTRY_VERIFY(parts.view()->dark());
            QTRY_COMPARE_WITH_TIMEOUT(hex(strips(parts).at(0)), u"#191919"_s, 3000);
            live = strips(parts);
        }
        ExplorerFdParts fresh;
        showAndActivate(fresh);
        load(fresh, fx.path());
        QTRY_COMPARE(tree(fresh)->model()->rowCount(), 2);
        const QList<QColor> reference = strips(fresh);
        for(int i = 0; i < live.size(); ++i) QCOMPARE(hex(live.at(i)), hex(reference.at(i)));
        QCOMPARE(hex(live.at(1)), u"#202020"_s);                            // MEASURED: dark command bar
        QCOMPARE(hex(live.at(2)), u"#191919"_s);                            // MEASURED: dark list
    }

    // A picture of the parts for the reviewer (only when FDPARTS_SHOTS names a folder): light and dark, with a selection and a hover.
    void capturesForReview() {
        const QString out = qEnvironmentVariable("FDPARTS_SHOTS");
        if(out.isEmpty()) QSKIP("set FDPARTS_SHOTS=<dir> to write the pictures");
        for(const bool dark : {false, true}) {
            setPalette(dark);
            Fixture fx; fx.mkdir(u"Documentos"_s); fx.mkdir(u"Imagens"_s); touch(fx.path(u"relatorio.txt"_s), 27); touch(fx.path(u"leia-me.txt"_s), 4000); touch(fx.path(u"b.log"_s), 90000);
            ExplorerFdParts parts;
            showAndActivate(parts, 306);
            load(parts, fx.path());
            auto* t = tree(parts);
            QTRY_COMPARE(t->model()->rowCount(), 5);
            t->setFocus();
            t->selectionModel()->setCurrentIndex(t->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            QTest::mouseMove(t->viewport(), QPoint(3, 3));
            QTest::mouseMove(t->viewport(), QPoint(300, t->visualRect(t->model()->index(3, 0)).top() + 14));
            QTest::qWait(300);
            QVERIFY(parts.grab().save(out + (dark ? u"/parts-dark.png"_s : u"/parts-light.png"_s)));
            if(dark) continue;
            for(const auto& [mode, name] : {std::pair{ExplorerFdParts::ViewMode::List, u"list"_s}, std::pair{ExplorerFdParts::ViewMode::Icons, u"icons"_s}}) {
                parts.setViewMode(mode);
                QTest::qWait(300);
                QVERIFY(parts.grab().save(out + u"/parts-light-"_s + name + u".png"_s));
            }
        }
    }

    // ---- 50 000 items (§6.7): the GUI thread is never held for long ----
    void fiftyThousandFilesDoNotFreezeTheGuiThread() {
        Fixture fx;
        QDir().mkpath(fx.path(u"grande"_s));
        for(int i = 0; i < 50000; ++i) {
            QFile f(fx.path(u"grande/arquivo-%1.txt"_s.arg(i, 5, 10, QLatin1Char('0'))));
            if(!f.open(QIODevice::WriteOnly)) QFAIL("could not create the fixture");
        }
        ExplorerFdParts parts;
        showAndActivate(parts);
        // CPU time of the GUI thread between two ticks of a 5 ms timer (wall time would only measure the machine's load)
        double lastCpu = threadCpuMs(), maxSlice = 0;
        QTimer beat; beat.setInterval(5);
        QObject::connect(&beat, &QTimer::timeout, &beat, [&] { const double now = threadCpuMs(); maxSlice = qMax(maxSlice, now - lastCpu); lastCpu = now; });
        beat.start();
        const double c0 = threadCpuMs();
        parts.setDirectory(fx.path(u"grande"_s));
        QTRY_VERIFY2_WITH_TIMEOUT(!parts.isLoading() && parts.itemCount() == 50000, "50 000 items did not load", 120000);
        const double loadCpu = threadCpuMs() - c0;
        // typing in the search box: the filter is O(n), debounced, never one pass per key
        lastCpu = threadCpuMs(); maxSlice = 0;
        const double f0 = threadCpuMs();
        for(const QString& text : {u"a"_s, u"ar"_s, u"arq"_s, u"arqu"_s, u"arquivo-4999"_s}) {
            parts.searchBox()->setText(text);
            QTest::qWait(1);
        }
        QTRY_COMPARE_WITH_TIMEOUT(parts.itemCount(), 10, 60000);
        const double filterCpu = threadCpuMs() - f0;
        qInfo("50k: load cpu %.0f ms, filter cpu %.0f ms, longest GUI slice %.0f ms", loadCpu, filterCpu, maxSlice);
        // measured on this Debug build (-O0) under load; the bounds are generous, a pass per key / a stat per file would blow through them
        QVERIFY2(maxSlice < 2500, qPrintable(u"longest GUI slice %1 ms"_s.arg(maxSlice)));
        QVERIFY2(filterCpu < 6000, qPrintable(u"filter cpu %1 ms"_s.arg(filterCpu)));
        // the rows are all 28 px tall with the uniform-height optimisation on (item 45(b): the first row must have a height)
        auto* t = tree(parts);
        QVERIFY(t->uniformRowHeights());
        parts.setSearchText(QString());
        QTRY_COMPARE_WITH_TIMEOUT(parts.itemCount(), 50000, 60000);
        QCOMPARE(t->visualRect(t->model()->index(0, 0)).height(), 28);
        QCOMPARE(t->visualRect(t->model()->index(1, 0)).top() - t->visualRect(t->model()->index(0, 0)).top(), 28);
    }

    // ---- the divider between the navigation pane and the list: real mouse events through the window, at the points the user can hit ----
    // The pane could not be resized at all (a fixed width, no handle). The Windows divider is a thin line with a wider invisible catch area: a 1 px
    // hit area is not something a person can aim at, so the catch area is at least 5 px (the 4 px between the pane and the list + 1 px of the list).
    static QPoint gapPoint(const ExplorerFdParts& p, int px) { return QPoint(p.navPane()->geometry().right() + 1 + px, p.navPane()->geometry().center().y()); }   // px = 0..3 the gap, 4 = the first px of the list
    // through the QWINDOW (QTest's widget overloads hand the event straight to the widget they are given, without looking at what is under the pointer):
    // the platform window delivers to the child under the point, as with a real mouse. `from` is in the coordinates of the top-level widget.
    static void mouseDrag(QWidget* top, QPoint from, int dx) {
        QWindow* w = top->windowHandle();
        QVERIFY(w);
        QTest::mousePress(w, Qt::LeftButton, Qt::NoModifier, from);
        for(int i = 1; i <= 8; ++i) { QTest::mouseMove(w, from + QPoint(dx * i / 8, 0)); QCoreApplication::processEvents(); }
        QTest::mouseRelease(w, Qt::LeftButton, Qt::NoModifier, from + QPoint(dx, 0));
        QCoreApplication::processEvents();
    }
    // ---- the widths of the columns the USER gave (W31-persist): real divider drags through the window; calculated widths are not the user's ----
    static QPoint columnDividerPoint(ExplorerFdParts& parts, int visual) {   // the right edge of the section, in the coordinates of the top-level widget
        QHeaderView* h = tree(parts)->header();
        const int logical = h->logicalIndex(visual);
        return h->viewport()->mapTo(&parts, QPoint(h->sectionViewportPosition(logical) + h->sectionSize(logical) - 1, 10));
    }
    static QList<int> sizes(ExplorerFdParts& parts) {
        QHeaderView* h = tree(parts)->header();
        QList<int> l; for(int v = 0; v < 4; ++v) l << h->sectionSize(h->logicalIndex(v));
        return l;
    }
    void aColumnTheUserNeverDraggedStaysAutomaticWhateverTheLayoutDoes() {
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s), 10);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        QTRY_COMPARE(tree(parts)->model()->rowCount(), 2);
        QCOMPARE(parts.view()->userColumnWidths(), (QList<int>{0, 0, 0, 0}));
        const int nameBefore = sizes(parts).at(0);
        parts.resize(900, 400);                       // the layout moves the Name column (calculated), not the user
        QTRY_VERIFY(sizes(parts).at(0) > nameBefore);
        QTest::qWait(500);
        QCOMPARE(parts.view()->userColumnWidths(), (QList<int>{0, 0, 0, 0}));
        QSignalSpy spy(parts.view(), &ExplorerFdView::userColumnsChanged);
        QTest::qWait(600);
        QCOMPARE(spy.count(), 0);                     // nothing to remember
    }
    void aDraggedDividerIsTheUsersWidthAndSurvivesFolderModeAndResize() {
        if(qgetenv("FDPARTS_MUTATE") == "autoonly") QSKIP("mutation switch");
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s), 10);
        Fixture other; other.mkdir(u"x"_s);
        ExplorerFdParts parts;
        showAndActivate(parts);
        if(parts.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only");
        parts.resize(900, 400);
        load(parts, fx.path());
        QTRY_COMPARE(tree(parts)->model()->rowCount(), 2);
        QTest::qWait(150);
        const QList<int> before = sizes(parts);
        QSignalSpy spy(parts.view(), &ExplorerFdView::userColumnsChanged);
        mouseDrag(&parts, columnDividerPoint(parts, 1), +30);     // Data
        const QList<int> after = sizes(parts);
        QVERIFY2(qAbs(after.at(1) - (before.at(1) + 30)) <= 2, qPrintable(u"Data %1 -> %2"_s.arg(before.at(1)).arg(after.at(1))));
        const QList<int> user = parts.view()->userColumnWidths();
        QCOMPARE(user.at(0), 0); QCOMPARE(user.at(2), 0); QCOMPARE(user.at(3), 0);   // only the column the user touched
        QCOMPARE(user.at(1), after.at(1));
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 2000);           // announced once, after the debounce
        // survives a new folder, a new window width and a round trip through another mode
        load(parts, other.path());
        QTRY_COMPARE(tree(parts)->model()->rowCount(), 1);
        parts.resize(1000, 400);
        QTest::qWait(300);
        QCOMPARE(sizes(parts).at(1), user.at(1));
        QCOMPARE(parts.view()->userColumnWidths(), user);
        // Name (not touched) took the extra room of the wider window
        QVERIFY(sizes(parts).at(0) >= before.at(0));
        // the Name divider: also a user width, absolute
        mouseDrag(&parts, columnDividerPoint(parts, 0), -40);
        QCOMPARE(parts.view()->userColumnWidths().at(0), sizes(parts).at(0));
        const int nome = sizes(parts).at(0);
        parts.resize(1100, 400);
        QTest::qWait(300);
        QCOMPARE(sizes(parts).at(0), nome);                       // no longer follows the window
        QCOMPARE(sizes(parts).at(1), user.at(1));
    }
    void aDoubleClickOnTheDividerThatFitsTheContentIsTheUsersToo() {
        Fixture fx; touch(fx.path(u"a-quite-long-file-name-that-is-wider-than-the-column-by-far-surely-yes-1234567890.txt"_s), 10);
        ExplorerFdParts parts;
        showAndActivate(parts);
        if(parts.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only");
        parts.resize(900, 400);
        load(parts, fx.path());
        QTRY_COMPARE(tree(parts)->model()->rowCount(), 1);
        QTest::qWait(150);
        const int before = sizes(parts).at(0);
        QWindow* w = parts.windowHandle();
        QVERIFY(w);
        const QPoint at = columnDividerPoint(parts, 0);
        QTest::mouseMove(w, at);
        QTest::mouseDClick(w, Qt::LeftButton, Qt::NoModifier, at);
        QCoreApplication::processEvents();
        const QList<int> user = parts.view()->userColumnWidths();
        QVERIFY2(sizes(parts).at(0) != before, "the double click changed nothing");
        QVERIFY2(user.at(0) > 0 && user.at(0) == sizes(parts).at(0), qPrintable(u"user %1 vs %2"_s.arg(user.at(0)).arg(sizes(parts).at(0))));
    }
    void restoringWidthsAppliesTheValidOnesAndIgnoresTheRest() {
        Fixture fx; touch(fx.path(u"a.txt"_s), 10);
        ExplorerFdParts parts;
        showAndActivate(parts);
        load(parts, fx.path());
        QTRY_COMPARE(tree(parts)->model()->rowCount(), 1);
        parts.view()->setUserColumnWidths({300, 0, 5, 99999});     // 5 and 99999 are not widths anybody dragged to: automatic
        QCOMPARE(parts.view()->userColumnWidths(), (QList<int>{300, 0, 0, 0}));
        QTest::qWait(100);
        QCOMPARE(sizes(parts).at(0), 300);
        QCOMPARE(sizes(parts).at(2), 120);
        parts.view()->setUserColumnWidths({});                     // empty: all automatic again
        QCOMPARE(parts.view()->userColumnWidths(), (QList<int>{0, 0, 0, 0}));
        QTest::qWait(100);
        QVERIFY(sizes(parts).at(0) != 300);
        parts.view()->setUserColumnWidths({0, 200, 0, 0});          // before any folder loads in a fresh view works as well
        ExplorerFdParts fresh;
        fresh.view()->setUserColumnWidths({0, 200, 0, 0});
        showAndActivate(fresh);
        load(fresh, fx.path());
        QTRY_COMPARE(tree(fresh)->model()->rowCount(), 1);
        QTest::qWait(150);
        QCOMPARE(sizes(fresh).at(1), 200);
    }
    void draggingTheDividerResizesTheNavigationPane() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        if(parts.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only (the offscreen screen of the scaled runs is 800x600 device px)");
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTest::qWait(150);
        const int before = parts.navPane()->width();
        mouseDrag(&parts, gapPoint(parts, 2), +60);
        const int wider = parts.navPane()->width();
        QVERIFY2(qAbs(wider - (before + 60)) <= 2, qPrintable(u"%1 -> %2"_s.arg(before).arg(wider)));
        // the list follows the pane: it starts right after it and keeps its right edge
        QCOMPARE(parts.view()->geometry().left(), parts.navPane()->geometry().right() + 1 + 4);
        QCOMPARE(parts.view()->geometry().right(), parts.width() - 1);
        mouseDrag(&parts, gapPoint(parts, 2), -90);
        const int narrower = parts.navPane()->width();
        QVERIFY2(qAbs(narrower - (wider - 90)) <= 2, qPrintable(u"%1 -> %2"_s.arg(wider).arg(narrower)));
        QCOMPARE(parts.navExtraWidth(), 0);   // a width the user chose is not something the window widens itself for
    }
    void theCatchAreaOfTheDividerIsAtLeastFivePixelsWide() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        if(parts.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only");
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTest::qWait(150);
        QStringList missed;
        int hit = 0;
        for(int px = 0; px <= 4; ++px) {   // the 4 px between the pane and the list, and the first px of the list
            const int before = parts.navPane()->width();
            mouseDrag(&parts, gapPoint(parts, px), +20);
            const int after = parts.navPane()->width();
            if(after - before >= 18 && after - before <= 22) ++hit; else missed << u"x+%1: %2 -> %3"_s.arg(px).arg(before).arg(after);
            const int back = parts.navPane()->width() - before;
            if(back) mouseDrag(&parts, gapPoint(parts, px), -back);
        }
        QVERIFY2(hit >= 5, qPrintable(u"only %1 of 5 px catch the mouse: %2"_s.arg(hit).arg(missed.join(u"; "_s))));
    }
    void theCursorOverTheDividerIsTheHorizontalResizeOne() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTest::qWait(150);
        QWidget* over = parts.childAt(gapPoint(parts, 2));
        QVERIFY2(over, "nothing is under the gap between the pane and the list (no divider)");
        QCOMPARE(over->cursor().shape(), Qt::SplitHCursor);
        // the scroll bar at the right edge of the pane and the first column of the list are not stolen by the divider
        QWidget* inPane = parts.childAt(QPoint(parts.navPane()->geometry().right() - 1, parts.navPane()->geometry().center().y()));
        QVERIFY(inPane && (inPane == parts.navPane() || parts.navPane()->isAncestorOf(inPane)));
        QWidget* inList = parts.childAt(QPoint(parts.view()->geometry().left() + 3, parts.view()->geometry().center().y()));
        QVERIFY(inList && (inList == parts.view() || parts.view()->isAncestorOf(inList)));
    }
    void theDividerStaysBetweenAMinimumAndHalfTheWidth() {
        ExplorerFdParts parts;
        showAndActivate(parts);
        if(parts.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only");
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTest::qWait(150);
        mouseDrag(&parts, gapPoint(parts, 2), -700);
        QCOMPARE(parts.navPane()->width(), 100);   // the main window's minimum (explorerchrome MainWindow::navPaneMinWidth)
        mouseDrag(&parts, gapPoint(parts, 2), +900);
        QVERIFY2(parts.navPane()->width() <= parts.width() / 2 && parts.navPane()->width() >= parts.width() / 2 - 2, qPrintable(QString::number(parts.navPane()->width())));
        QVERIFY(parts.view()->width() >= 240);   // the list keeps its minimum
        // a smaller window pulls a wide pane back (never the list under 240 px) and the pane does not move when the window grows
        parts.resize(560, 400);
        QTest::qWait(100);
        QVERIFY2(parts.navPane()->width() <= 280, qPrintable(QString::number(parts.navPane()->width())));
        QVERIFY(parts.view()->width() >= 240);
    }
    // ---- the header bar after the last section: the user's capture showed a LIGHTER band there (the style's empty-area colour from the palette) ----
    // QHeaderView paints the room right of the last section itself (CE_HeaderEmptyArea); it must be the colour of the sections (the list's own colour:
    // #FFFFFF / #191919, measured: "o fundo do cabecalho = o fundo da lista"). The band only exists once a column is narrower than the room (the user
    // dragged a divider), so the slot drags the Name divider with the real mouse and looks at the band, in both themes and at three widths.
    void theHeaderBarIsOneColourAfterTheLastSection_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<int>("width");
        for(const bool dark : {false, true})
            for(const int w : {704, 840, 975})
                QTest::newRow(qPrintable(u"%1-%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(w))) << dark << w;
    }
    void theHeaderBarIsOneColourAfterTheLastSection() {
        QFETCH(bool, dark);
        QFETCH(int, width);
        setPalette(dark);
        Fixture fx; fx.mkdir(u"pasta"_s); touch(fx.path(u"a.txt"_s), 10);
        ExplorerFdParts parts;
        showAndActivate(parts);
        if(parts.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only (the offscreen screen of the scaled runs is 800x600 device px)");
        parts.resize(width, 400);
        load(parts, fx.path());
        auto* t = tree(parts);
        QTRY_COMPARE(t->model()->rowCount(), 2);
        QTest::qWait(150);
        QHeaderView* h = t->header();
        const QString expected = dark ? u"#191919"_s : u"#FFFFFF"_s;
        const auto look = [&](const char* when) {
            const QImage img = h->viewport()->grab().toImage();
            const int end = h->length() - h->offset();
            QStringList bad;
            // the band right of the last section (when there is one), three rows of the header (the label lives lower than y 4: the rows are text-free)
            for(int x = end + 4; x < h->viewport()->width() - 2; x += 17)
                for(const int y : {2, 3, 24}) { const QString c = hex(pixelAt(img, QPointF(x, y), 1.0)); if(c != expected) bad << u"x%1 y%2 %3"_s.arg(x).arg(y).arg(c); }
            // the sections themselves (a text-free spot of the last section)
            const int lastEnd = h->sectionViewportPosition(h->logicalIndex(3)) + h->sectionSize(h->logicalIndex(3));
            if(lastEnd - 6 < h->viewport()->width()) { const QString c = hex(pixelAt(img, QPointF(lastEnd - 6, 3), 1.0)); if(c != expected) bad << u"section x%1 %2"_s.arg(lastEnd - 6).arg(c); }
            QVERIFY2(bad.isEmpty(), qPrintable(u"%1 (%2 px wide, band from x=%3): %4"_s.arg(QString::fromLatin1(when)).arg(width).arg(end).arg(bad.mid(0, 6).join(u"; "_s))));
        };
        look("before any drag");
        // drag the Name divider 230 px to the left: the other columns keep their width, the room appears at the right
        const int dividerX = h->sectionViewportPosition(0) + h->sectionSize(0) - 1;
        const QPoint from = h->viewport()->mapTo(&parts, QPoint(dividerX, 10));
        mouseDrag(&parts, from, -230);   // Name stops at the minimum section size (40)
        QTest::mouseMove(parts.windowHandle(), QPoint(parts.width() / 2, parts.height() / 2));   // (the title under the pointer has another colour)
        QTest::qWait(100);
        const int end = h->length() - h->offset();
        QVERIFY2(end + 20 < h->viewport()->width(), qPrintable(u"the drag left no band (sections end at %1 of %2): the slot proves nothing"_s.arg(end).arg(h->viewport()->width())));
        look("after dragging the Nome divider");
    }
    void theDividerWorksMirroredToo() {
        ExplorerFdParts parts;
        parts.setLayoutDirection(Qt::RightToLeft);
        showAndActivate(parts);
        if(parts.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only");
        QTRY_VERIFY(parts.navTree() != nullptr);
        QTest::qWait(150);
        const QRect nav = parts.navPane()->geometry();
        QVERIFY(nav.left() > parts.width() / 2);   // the pane is at the right
        const int before = nav.width();
        mouseDrag(&parts, QPoint(nav.left() - 3, nav.center().y()), -40);   // towards the list = wider pane
        QVERIFY2(qAbs(parts.navPane()->width() - (before + 40)) <= 2, qPrintable(u"%1 -> %2"_s.arg(before).arg(parts.navPane()->width())));
    }
};

QTEST_MAIN(TstFdParts)
#include "tst_fdparts.moc"
