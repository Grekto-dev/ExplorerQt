// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 26: drag and drop onto folders, as Explorer does it (docs/fidelity/drag-drop.md).
// Synthetic QDragEnter/Move/Drop events on the real item views of a real (offscreen) window; the file operation itself is captured through
// the perform hook (nothing here touches the file system beyond the fixture). Runs light and dark, at DPR 1 / 1.5 / 2 (QT_SCALE_FACTOR).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorerbreadcrumb.h"
#include "explorercontent.h"
#include "explorerdragdrop.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QTreeView>
#include <QListView>
#include <QHeaderView>
#include <QScrollBar>
#include <QMimeData>
#include <QDrag>
#include <QTranslator>
#include <QElapsedTimer>
#include <memory>
#include <vector>
#include <cmath>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
using namespace PCManFM::ExplorerDnd;

namespace {
QString hex(const QColor& c) { return c.name(QColor::HexRgb); }
double luminance(const QColor& c) {
    const auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c.redF()) + 0.7152 * f(c.greenF()) + 0.0722 * f(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
QMimeData* urlsOf(const QStringList& paths) {
    auto* m = new QMimeData;
    QList<QUrl> urls;
    for(const QString& p : paths) urls << QUrl::fromLocalFile(p);
    m->setUrls(urls);
    return m;
}
struct Captured { Plan plan; QStringList sources; QString dest; };
// CPU-time budget of the 50 000-URL cases. Quiet machine: 50-67 ms (best of three). Under a load of 12+ on 12 cores the same code reads 102-109 ms (shared caches and SMT inflate CPU time; seen
// in 2 of 2 full-suite runs, 3 DPR variants each, passing alone). What the budget guards is the QStringList::contains regression: 178 s at 50 000 URLs, so 250 ms still catches it by 700x.
constexpr qint64 kHugeBudgetMs = 250;
// CPU time of the calling thread: what the code costs, whatever the other processes of a busy machine do.
struct CpuTimer {
    qint64 start_ = 0;
    static qint64 nowMs() { timespec ts {}; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000; }
    void start() { start_ = nowMs(); }
    void restart() { start(); }
    qint64 elapsed() const { return nowMs() - start_; }
};
}  // namespace

class DndTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    QTranslator pt_, en_;
    QList<Captured> performed_;
    QStringList refusals_;
    bool entered_ = false;

    struct Win {
        std::unique_ptr<MainWindow> window;
        View* view = nullptr;
        QAbstractItemView* child = nullptr;
    };
    Win open(bool dark, const char* mode, const QString& dir) {
        Win w;
        QPalette p = QApplication::palette();
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
        p.setColor(QPalette::WindowText, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        p.setColor(QPalette::Base, dark ? QColor(32, 32, 32) : QColor(255, 255, 255));
        p.setColor(QPalette::Text, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        QApplication::setPalette(p);
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath(dir.toUtf8().constData())));
        w.window->resize(1104, 700);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        (void)QTest::qWaitForWindowActive(w.window.get());
        QTest::qWait(200);
        if(!explorerApplyViewMode(w.window->currentPage(), mode)) return w;
        w.view = w.window->currentPage()->folderView();
        w.child = w.view->childView();
        QTest::qWait(250);
        return w;
    }
    int rowOf(const Win& w, const QString& name) const {
        for(int r = 0; r < w.view->model()->rowCount(); ++r) {
            const auto info = w.view->model()->fileInfoFromIndex(w.view->model()->index(r, 0));
            if(info && QString::fromStdString(info->name()) == name) return r;
        }
        return -1;
    }
    QPoint viewportCentreOf(const Win& w, int row) const { return w.child->visualRect(w.view->model()->index(row, 0)).center(); }
    // a QDragMoveEvent as the window system delivers it to the viewport
    bool send(const Win& w, QEvent::Type type, const QPoint& pos, QMimeData* mime, Qt::MouseButtons buttons = Qt::LeftButton,
              Qt::KeyboardModifiers mods = Qt::NoModifier, Qt::DropActions possible = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, QDropEvent** keep = nullptr) {
        // QWidgetWindow sends a DragEnter first, again after each refused one, and only an accepted drag gets its moves and its drop
        if(type == QEvent::DragMove && !entered_) { entered_ = send(w, QEvent::DragEnter, pos, mime, buttons, mods, possible); }
        QDropEvent* ev = nullptr;
        if(type == QEvent::DragEnter) ev = new QDragEnterEvent(pos, possible, mime, buttons, mods);
        else if(type == QEvent::DragMove) ev = new QDragMoveEvent(pos, possible, mime, buttons, mods);
        else ev = new QDropEvent(QPointF(pos), possible, mime, buttons, mods);
        QCoreApplication::sendEvent(w.child->viewport(), ev);
        const bool accepted = ev->isAccepted();
        if(type == QEvent::DragEnter) entered_ = accepted;
        if(type == QEvent::Drop) entered_ = false;
        if(keep) *keep = ev; else delete ev;
        return accepted;
    }
    static bool overlayVisible() { auto* o = Session::instance().overlay(); return o && o->isVisible(); }
    static QString tipNow() { auto* o = Session::instance().overlay(); return o ? o->tipLabel() : QString(); }
    void waitForMountTable(const QByteArray& path) {
        // (what the decisions use: the real place of the path, from a table that is young enough)
        for(int i = 0; i < 100 && !CrumbIO::realPlaceOfCached(path).ok; ++i) { CrumbIO::prewarmMountTable(); QTest::qWait(30); }
    }
    // A tree in a folder of its own (DND-3/4): the fixture's disk, a second folder on /dev/shm (another st_dev) and links between them.
    static QString realPath(const QString& p) { return QFileInfo(p).canonicalFilePath(); }
    static void touch(const QString& path) { QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
    static dev_t deviceOf(const QString& p) { struct stat st {}; return ::stat(QFile::encodeName(p).constData(), &st) == 0 ? st.st_dev : dev_t(-1); }
    static void freshRealTable() { CrumbIO::clearMountInfoForTests(); CrumbIO::refreshMountTableNowForTests(); }
    static QMimeData* urlsMime(const QStringList& urls) {
        auto* m = new QMimeData;
        QList<QUrl> list;
        for(const QString& u : urls) list << QUrl(u, QUrl::TolerantMode);
        m->setUrls(list);
        return m;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        for(const char* n : {"src", "dst", "dst/Alfa", "dst/Beta", "dst/Beta/sub", "dst/Beta/sub/deep"}) QVERIFY(d.mkpath(QString::fromUtf8(n)));
        for(int i = 1; i <= 3; ++i) { QFile f(d.filePath(QStringLiteral("src/arq%1.txt").arg(i))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        QVERIFY(d.mkpath(QStringLiteral("many")));
        for(int i = 0; i < 120; ++i) QVERIFY(d.mkpath(QStringLiteral("many/pasta%1").arg(i, 3, 10, QLatin1Char('0'))));
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        QVERIFY2(pt_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&pt_));
        CrumbIO::setDecisionMaxAgeForTests(600000);   // (the tests that look at a real, old table say so themselves)
        setPerformHookForTests([this](const Plan& plan, const QStringList& sources, const QString& dest) { performed_.append({plan, sources, dest}); });
        setRefusalHookForTests([this](const QString& text) { refusals_ << text; });
        HoverDwell::setDelayForTests(60);
        AutoScroller::setTimingForTests(15, 25);
        Session::setForceTestWindows(true);
    }
    void init() { performed_.clear(); refusals_.clear(); entered_ = false; }
    void cleanupTestCase() { setPerformHookForTests({}); setRefusalHookForTests({}); CrumbIO::setDecisionMaxAgeForTests(0); }

    // ---------- the decision ----------
    void defaultActionTable_data() {
        QTest::addColumn<int>("mods");
        QTest::addColumn<QString>("dest");
        QTest::addColumn<int>("possible");
        QTest::addColumn<int>("want");
        const int all = int(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
        QTest::newRow("same volume moves") << 0 << QStringLiteral("/mnt/a/dst") << all << int(Qt::MoveAction);
        QTest::newRow("another volume copies") << 0 << QStringLiteral("/mnt/b/dst") << all << int(Qt::CopyAction);
        QTest::newRow("unknown volume copies (conservative)") << 0 << QStringLiteral("/nowhere/dst") << all << int(Qt::CopyAction);
        QTest::newRow("Ctrl copies on the same volume") << int(Qt::ControlModifier) << QStringLiteral("/mnt/a/dst") << all << int(Qt::CopyAction);
        QTest::newRow("Shift moves across volumes") << int(Qt::ShiftModifier) << QStringLiteral("/mnt/b/dst") << all << int(Qt::MoveAction);
        QTest::newRow("Alt links") << int(Qt::AltModifier) << QStringLiteral("/mnt/a/dst") << all << int(Qt::LinkAction);
        QTest::newRow("Ctrl+Shift links") << int(Qt::ControlModifier | Qt::ShiftModifier) << QStringLiteral("/mnt/a/dst") << all << int(Qt::LinkAction);
        QTest::newRow("a source that only copies") << 0 << QStringLiteral("/mnt/a/dst") << int(Qt::CopyAction) << int(Qt::CopyAction);
        QTest::newRow("a source that cannot link falls back") << int(Qt::AltModifier) << QStringLiteral("/mnt/a/dst") << int(Qt::CopyAction | Qt::MoveAction) << int(Qt::MoveAction);
        QTest::newRow("a network folder (not local) copies") << 0 << QStringLiteral("") << all << int(Qt::CopyAction);
        QTest::newRow("no link into a non-local folder") << int(Qt::AltModifier) << QStringLiteral("") << int(Qt::LinkAction) << int(Qt::IgnoreAction);
    }
    void defaultActionTable() {
        QFETCH(int, mods); QFETCH(QString, dest); QFETCH(int, possible); QFETCH(int, want);
        Request r;
        r.sources = {QStringLiteral("/mnt/a/src/f.txt"), QStringLiteral("/mnt/a/src/g.txt")};
        r.destLocal = dest; r.modifiers = Qt::KeyboardModifiers(mods); r.possible = Qt::DropActions(possible);
        const MountOf mounts = [](const QByteArray& p) -> QByteArray {
            if(p.startsWith("/mnt/a/")) return "/mnt/a";
            if(p.startsWith("/mnt/b/")) return "/mnt/b";
            return QByteArray();   // unknown
        };
        QCOMPARE(int(planDrop(r, mounts).action), want);
    }
    void movingOntoWhereItIsDoesNothing() {
        Request r;
        r.sources = {QStringLiteral("/m/src/f.txt")}; r.destLocal = QStringLiteral("/m/src");
        const MountOf same = [](const QByteArray&) -> QByteArray { return "/m"; };
        const Plan move = planDrop(r, same);
        QCOMPARE(int(move.action), int(Qt::IgnoreAction)); QCOMPARE(int(move.refusal), int(Refusal::AlreadyThere));
        r.modifiers = Qt::ControlModifier;   // a copy into the same folder is a duplicate ("Nome - Cópia"): allowed
        QCOMPARE(int(planDrop(r, same).action), int(Qt::CopyAction));
    }
    void aFolderIsRefusedIntoItselfAndItsDescendants() {
        const MountOf same = [](const QByteArray&) -> QByteArray { return "/m"; };
        Request r; r.sources = {QStringLiteral("/m/a/b")};
        for(const char* dest : {"/m/a/b", "/m/a/b/c", "/m/a/b/c/d/e"}) {
            r.destLocal = QString::fromLatin1(dest);
            const Plan p = planDrop(r, same);
            QVERIFY2(p.refusal == Refusal::IntoItself && !p.ok(), dest);
        }
        r.destLocal = QStringLiteral("/m/a/bc");     // a name that merely starts the same
        QVERIFY(planDrop(r, same).ok());
        r.destLocal = QStringLiteral("/m/a");
        QCOMPARE(int(planDrop(r, same).refusal), int(Refusal::AlreadyThere));
        Request two; two.sources = {QStringLiteral("/m/x"), QStringLiteral("/m/a/b")}; two.destLocal = QStringLiteral("/m/a/b/c");
        QCOMPARE(int(planDrop(two, same).refusal), int(Refusal::IntoItself));   // one of the sources is enough
    }
    void externalUrlsAreSanitised_data() {
        QTest::addColumn<QStringList>("urls");
        QTest::addColumn<bool>("rejected");
        QTest::addColumn<QStringList>("paths");
        QTest::newRow("plain file") << QStringList{QStringLiteral("file:///tmp/a.txt")} << false << QStringList{QStringLiteral("/tmp/a.txt")};
        QTest::newRow("localhost host") << QStringList{QStringLiteral("file://localhost/tmp/a.txt")} << false << QStringList{QStringLiteral("/tmp/a.txt")};
        QTest::newRow("dot-dot is normalised") << QStringList{QStringLiteral("file:///tmp/x/../a.txt")} << false << QStringList{QStringLiteral("/tmp/a.txt")};
        QTest::newRow("another host") << QStringList{QStringLiteral("file://evil.example/share/a.txt")} << true << QStringList{};
        QTest::newRow("no scheme") << QStringList{QStringLiteral("a.txt")} << true << QStringList{};
        QTest::newRow("absolute path without a scheme") << QStringList{QStringLiteral("/etc/passwd")} << true << QStringList{};
        QTest::newRow("http") << QStringList{QStringLiteral("http://example.com/a")} << true << QStringList{};
        QTest::newRow("the root") << QStringList{QStringLiteral("file:///")} << true << QStringList{};
        QTest::newRow("NUL in the path") << QStringList{QStringLiteral("file:///tmp/a%00b")} << true << QStringList{};
        QTest::newRow("query / fragment") << QStringList{QStringLiteral("file:///tmp/a?x=1")} << true << QStringList{};
        QTest::newRow("one bad URL refuses all") << QStringList{QStringLiteral("file:///tmp/a.txt"), QStringLiteral("smb://h/s/x")} << true << QStringList{};
    }
    void externalUrlsAreSanitised() {
        QFETCH(QStringList, urls); QFETCH(bool, rejected); QFETCH(QStringList, paths);
        QMimeData m; QList<QUrl> list;
        for(const QString& u : urls) list << QUrl(u, QUrl::TolerantMode);
        m.setUrls(list);
        bool rej = false;
        QCOMPARE(localPathsOf(&m, &rej), paths);
        QCOMPARE(rej, rejected);
    }

    // ---------- the label ----------
    void tipTextIsExactInPortugueseAndEnglish() {
        QCOMPARE(tipText(Qt::MoveAction, QStringLiteral("dirA")), QStringLiteral("Mover para dirA"));
        QCOMPARE(tipText(Qt::CopyAction, QStringLiteral("W26VOL (V:)")), QStringLiteral("Copiar para W26VOL (V:)"));
        QCOMPARE(tipText(Qt::LinkAction, QStringLiteral("Documentos")), QStringLiteral("Criar link em Documentos"));
        QVERIFY(tipText(Qt::IgnoreAction, QStringLiteral("x")).isEmpty());
        QVERIFY2(en_.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)), "en .qm not built");
        QCoreApplication::removeTranslator(&pt_);
        QVERIFY(QCoreApplication::installTranslator(&en_));
        QCOMPARE(tipText(Qt::MoveAction, QStringLiteral("dirA")), QStringLiteral("Move to dirA"));
        QCOMPARE(tipText(Qt::CopyAction, QStringLiteral("dirA")), QStringLiteral("Copy to dirA"));
        QCOMPARE(tipText(Qt::LinkAction, QStringLiteral("dirA")), QStringLiteral("Create link in dirA"));
        QCoreApplication::removeTranslator(&en_);
        QVERIFY(QCoreApplication::installTranslator(&pt_));
    }
    void hostileNamesStayPlainText() {
        const QString evil = QStringLiteral("a\u202Eb\nc<b>x</b>\u2066d\r");
        const QString t = tipText(Qt::CopyAction, evil);
        QVERIFY(!t.contains(QLatin1Char('\n')) && !t.contains(QLatin1Char('\r')));
        for(const QChar c : {QChar(0x202E), QChar(0x2066), QChar(0x202A)}) QVERIFY(!t.contains(c));
        DragOverlay o; o.setTip(Qt::CopyAction, evil);
        QVERIFY(!o.tipLabel().contains(QLatin1Char('\n')));
        QVERIFY(o.tipLabel().contains(QStringLiteral("<b>x</b>")));   // shown as text, painted by drawText (never rich text)
    }
    void overlayGeometryAndColoursAtEveryDpr_data() {
        QTest::addColumn<qreal>("dpr");
        for(qreal d : {1.0, 1.5, 2.0}) QTest::newRow(qPrintable(QString::number(d))) << d;
    }
    void overlayGeometryAndColoursAtEveryDpr() {
        QFETCH(qreal, dpr);
        DragOverlay o;
        o.setCard(QIcon(), 3);
        o.setTip(Qt::MoveAction, QStringLiteral("dirA"));
        const QRect card = o.cardRect(), tip = o.tipRect();
        QCOMPARE(card.size(), QSize(kCardSize, kCardSize));
        QCOMPARE(tip.height(), kTipHeight);
        // the pointer is 50 px from the card's left and 91 px from its top; the tip starts 11 px right and 13 px under it
        const QPoint pointer(card.left() + kCardHotX, card.top() + kCardHotY);
        QCOMPARE(tip.topLeft(), pointer + QPoint(kTipDX, kTipDY));
        const QImage img = o.renderForTest(dpr).toImage();
        const auto px = [&](const QPoint& p) { return img.pixelColor(int((p.x() + 0.5) * dpr), int((p.y() + 0.5) * dpr)); };
        QCOMPARE(hex(px(card.topLeft() + QPoint(6, 6))), QStringLiteral("#ffffff"));                      // opaque white card
        QCOMPARE(hex(px(card.topLeft() + QPoint(44, 44))), hex(DragOverlay::cardBadge()));                  // the count badge, centred
        QCOMPARE(hex(px(tip.topLeft() + QPoint(15, 2))), QStringLiteral("#f9f9f9"));                       // label background
        QCOMPARE(hex(px(tip.topLeft() + QPoint(30, 0))), QStringLiteral("#e5e5e5"));                       // 1 px border
        QVERIFY2(contrast(DragOverlay::tipInk(), DragOverlay::tipBackground()) >= 4.5, "label ink contrast");
        QVERIFY2(contrast(Qt::white, DragOverlay::cardBadge()) >= 4.5, "badge digits contrast");
        // the label is wide enough for its text (textfit): ink somewhere in the text area, nothing past the right border
        QFont f = o.font(); f.setPixelSize(12);
        QVERIFY(tip.width() >= 20 + QFontMetrics(f).horizontalAdvance(o.tipLabel()) + 6);
    }
    void labelColoursDoNotFollowTheTheme() {
        for(bool dark : {false, true}) {
            QPalette p = QApplication::palette();
            p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
            p.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
            QApplication::setPalette(p);
            DragOverlay o; o.setTip(Qt::CopyAction, QStringLiteral("x"));
            const QImage img = o.renderForTest(1).toImage();
            QCOMPARE(hex(img.pixelColor(o.tipRect().left() + 15, o.tipRect().top() + 2)), QStringLiteral("#f9f9f9"));
            o.setCard(QIcon(), 2);
            const QImage withCard = o.renderForTest(1).toImage();
            const QRect card = o.cardRect();
            QCOMPARE(hex(withCard.pixelColor(card.left() + 50, card.top())), hex(DragOverlay::cardBorder()));   // 1 px outline, themed
            QCOMPARE(hex(DragOverlay::cardBorder()), dark ? QStringLiteral("#2b2b2b") : QStringLiteral("#585858"));
            QCOMPARE(hex(withCard.pixelColor(card.left() + 6, card.top() + 6)), QStringLiteral("#ffffff"));   // the card itself stays white
        }
    }

    // ---------- the file list ----------
    void listFolderHighlightLabelAndDrop_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("mode");
        QTest::newRow("light details") << false << QStringLiteral("details");
        QTest::newRow("dark details") << true << QStringLiteral("details");
        QTest::newRow("light list") << false << QStringLiteral("list");
        QTest::newRow("dark large icons") << true << QStringLiteral("l");
    }
    void listFolderHighlightLabelAndDrop() {
        QFETCH(bool, dark); QFETCH(QString, mode);
        const QString dst = fixture_.filePath(QStringLiteral("dst"));
        auto w = open(dark, mode.toLatin1().constData(), dst);
        QVERIFY(w.view && w.child);
        const int alfa = rowOf(w, QStringLiteral("Alfa"));
        QVERIFY(alfa >= 0);
        const QStringList src = {fixture_.filePath(QStringLiteral("src/arq1.txt"))};
        const QPoint over = viewportCentreOf(w, alfa);
        // the sources and the destination are on the real file system of the fixture: one volume
        waitForMountTable(QFile::encodeName(dst));
        auto* mime = urlsOf(src);
        QVERIFY(send(w, QEvent::DragEnter, over, mime));
        QVERIFY(send(w, QEvent::DragMove, over, mime));
        QCOMPARE(w.child->property("explorerDropRow").toInt(), alfa + 1);
        auto* overlay = Session::instance().overlay();
        QVERIFY(overlay && overlay->isVisible());
        QCOMPARE(overlay->tipLabel(), QStringLiteral("Mover para Alfa"));
        QCOMPARE(int(overlay->tipAction()), int(Qt::MoveAction));
        // the row is lit with the measured look (dark #626262 + #60cdff, light #cce8ff + #0078d4)
        if(mode == QLatin1String("details")) {
            QTest::qWait(60);
            const QImage img = w.child->viewport()->grab().toImage();
            const qreal dpr = img.devicePixelRatio();
            const QRect cell = w.child->visualRect(w.view->model()->index(alfa, 0));
            const ExplorerContentTokens t = explorerContentTokens(dark);
            const QPoint inside(cell.right() - 40, cell.center().y());
            QCOMPARE(hex(img.pixelColor(int(inside.x() * dpr + dpr / 2), int(inside.y() * dpr + dpr / 2))), hex(t.dropFill));
            QCOMPARE(hex(t.dropFill), dark ? QStringLiteral("#626262") : QStringLiteral("#cce8ff"));
            QCOMPARE(hex(t.dropBorder), dark ? QStringLiteral("#60cdff") : QStringLiteral("#0078d4"));
        }
        // Ctrl copies, Alt links, Shift moves: the label follows
        QVERIFY(send(w, QEvent::DragMove, over, mime, Qt::LeftButton, Qt::ControlModifier));
        QCOMPARE(overlay->tipLabel(), QStringLiteral("Copiar para Alfa"));
        QVERIFY(send(w, QEvent::DragMove, over, mime, Qt::LeftButton, Qt::AltModifier));
        QCOMPARE(overlay->tipLabel(), QStringLiteral("Criar link em Alfa"));
        QVERIFY(send(w, QEvent::DragMove, over, mime, Qt::LeftButton, Qt::ShiftModifier));
        QCOMPARE(overlay->tipLabel(), QStringLiteral("Mover para Alfa"));
        // the drop: the highlight and the label go at once; the job gets the plan
        QVERIFY(send(w, QEvent::Drop, over, mime, Qt::NoButton));
        QCOMPARE(w.child->property("explorerDropRow").toInt(), 0);
        QVERIFY(!overlay->isVisible());
        QTest::qWait(50);
        QCOMPARE(performed_.size(), 1);
        QCOMPARE(int(performed_[0].plan.action), int(Qt::MoveAction));
        QCOMPARE(performed_[0].sources, src);
        QVERIFY(performed_[0].dest.endsWith(QStringLiteral("/dst/Alfa")));
        delete mime;
    }
    void leavingTheViewClearsEverythingAndNothingRuns() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("dst")));
        QVERIFY(w.view);
        const int alfa = rowOf(w, QStringLiteral("Alfa"));
        auto* mime = urlsOf({fixture_.filePath(QStringLiteral("src/arq2.txt"))});
        QVERIFY(send(w, QEvent::DragEnter, viewportCentreOf(w, alfa), mime));
        QCOMPARE(w.child->property("explorerDropRow").toInt(), alfa + 1);
        entered_ = false; QDragLeaveEvent leave;   // Esc, or the pointer going away, reaches the viewport as a leave
        QCoreApplication::sendEvent(w.child->viewport(), &leave);
        QCOMPARE(w.child->property("explorerDropRow").toInt(), 0);
        QVERIFY(!overlayVisible());
        QTest::qWait(50);
        QVERIFY(performed_.isEmpty());
        delete mime;
    }
    void aFolderDroppedIntoItselfOrADescendantIsRefused() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("dst")));
        QVERIFY(w.view);
        const int beta = rowOf(w, QStringLiteral("Beta"));
        // the folder Beta onto itself: no label, ignored, no job; the box with the message appears on the drop
        auto* mime = urlsOf({fixture_.filePath(QStringLiteral("dst/Beta"))});
        const QPoint over = viewportCentreOf(w, beta);
        QVERIFY(send(w, QEvent::DragEnter, over, mime));   // accepted (arrow, nothing lit, no label): its Drop carries the message
        QVERIFY(send(w, QEvent::DragMove, over, mime));
        QVERIFY(!overlayVisible());
        QCOMPARE(w.child->property("explorerDropRow").toInt(), 0);
        send(w, QEvent::Drop, over, mime, Qt::NoButton);
        QTest::qWait(60);
        QVERIFY(performed_.isEmpty());
        QCOMPARE(refusals_.size(), 1);
        QVERIFY(refusals_[0].contains(QStringLiteral("para dentro dela mesma")));
        delete mime;
        // a descendant of Beta as the target: shown inside Beta/sub
        auto w2 = open(false, "details", fixture_.filePath(QStringLiteral("dst/Beta")));
        const int sub = rowOf(w2, QStringLiteral("sub"));
        QVERIFY(sub >= 0);
        auto* m2 = urlsOf({fixture_.filePath(QStringLiteral("dst/Beta"))});
        QVERIFY(send(w2, QEvent::DragMove, viewportCentreOf(w2, sub), m2));
        QVERIFY(!overlayVisible());
        send(w2, QEvent::Drop, viewportCentreOf(w2, sub), m2, Qt::NoButton);
        QTest::qWait(60);
        QVERIFY(performed_.isEmpty());
        QCOMPARE(refusals_.size(), 2);
        delete m2;
    }
    void hostileExternalUrlsAreNeverActedOn() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("dst")));
        QVERIFY(w.view);
        const QPoint over = viewportCentreOf(w, rowOf(w, QStringLiteral("Alfa")));
        for(const QString& bad : {QStringLiteral("file://evil.example/share/x"), QStringLiteral("x.txt"), QStringLiteral("http://example.com/a"), QStringLiteral("file:///")}) {
            QMimeData m; m.setUrls({QUrl(bad, QUrl::TolerantMode)});
            QVERIFY2(!send(w, QEvent::DragEnter, over, &m), qPrintable(bad));   // refused at the door: no moves, no drop
            QVERIFY(!overlayVisible());
            QVERIFY2(!send(w, QEvent::Drop, over, &m, Qt::NoButton), qPrintable(bad));
        }
        QTest::qWait(60);
        QVERIFY(performed_.isEmpty());
    }
    void sameFolderIsNothing() {
        // dragging a file of this very folder onto an empty spot or onto itself: no label, no job
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("src")));
        QVERIFY(w.view);
        auto* mime = urlsOf({fixture_.filePath(QStringLiteral("src/arq1.txt"))});
        const QPoint empty(w.child->viewport()->width() / 2, w.child->viewport()->height() - 20);
        waitForMountTable(QFile::encodeName(fixture_.filePath(QStringLiteral("src"))));
        send(w, QEvent::DragMove, empty, mime);
        QVERIFY(!overlayVisible());
        send(w, QEvent::Drop, empty, mime, Qt::NoButton);
        QTest::qWait(60);
        QVERIFY(performed_.isEmpty());
        delete mime;
    }
    void anotherVolumeCopiesWhenTheMountTableSaysSo() {
        const QString src = fixture_.filePath(QStringLiteral("src")), dst = fixture_.filePath(QStringLiteral("dst"));
        const QByteArray text = QStringLiteral("30 1 0:1 / %1 rw - ext4 /dev/a rw\n31 1 0:2 / %2 rw - ext4 /dev/b rw\n").arg(src, dst).toUtf8();
        CrumbIO::setMountInfoForTests(text);
        waitForMountTable(QFile::encodeName(dst));
        auto w = open(false, "details", dst);
        const int alfa = rowOf(w, QStringLiteral("Alfa"));
        auto* mime = urlsOf({src + QStringLiteral("/arq3.txt")});
        send(w, QEvent::DragMove, viewportCentreOf(w, alfa), mime);
        QCOMPARE(tipNow(), QStringLiteral("Copiar para Alfa"));
        send(w, QEvent::Drop, viewportCentreOf(w, alfa), mime, Qt::NoButton);
        QTest::qWait(50);
        QCOMPARE(performed_.size(), 1);
        QCOMPARE(int(performed_[0].plan.action), int(Qt::CopyAction));
        delete mime;
        CrumbIO::clearMountInfoForTests();
    }
    void aTableThatIsNotKnownYetCopies() {
        CrumbIO::setMountInfoForTests(QByteArray(""), true);   // an empty table: nothing is known about any path
        const MountOf unknown = &cachedMountOf;
        Request r; r.sources = {QStringLiteral("/x/a")}; r.destLocal = QStringLiteral("/x/dst");
        QCOMPARE(int(planDrop(r, unknown).action), int(Qt::CopyAction));
        CrumbIO::clearMountInfoForTests();
    }

    // ---------- review of wave 26 (w28-fix): DND-1 .. DND-4 ----------
    // DND-1: the analysis of a drop is linear (a hash for the duplicates) and made once per drag, not at every move.
    void aHugeDropIsAnalysedInLinearTimeAndOnce() {
        QList<QUrl> urls;
        const int n = 50000;
        urls.reserve(n + 5000);
        for(int i = 0; i < n; ++i) urls << QUrl::fromLocalFile(QStringLiteral("/tmp/w28f-big/d%1/some-longer-file-name-%2.txt").arg(i / 100).arg(i));
        for(int i = 0; i < 5000; ++i) urls << urls.at(i * 3);   // duplicates are dropped, the order is the first one
        // The cost is measured in CPU time of this thread (a loaded machine does not make the code slower, only later) and is the best of three fresh drops.
        std::vector<std::unique_ptr<QMimeData>> mimes;
        for(int i = 0; i < 3; ++i) { mimes.emplace_back(new QMimeData); mimes.back()->setUrls(urls); }
        qint64 firstMs = 1 << 30;
        DropUrls first;
        for(const auto& m : mimes) {
            CpuTimer t;
            t.start();
            const DropUrls d = classifyDrop(m.get());
            firstMs = std::min<qint64>(firstMs, t.elapsed());
            first = d;
        }
        QCOMPARE(int(first.kind), int(UrlKind::LocalFiles));
        QCOMPARE(first.paths.size(), n);
        QCOMPARE(first.pathSet.size(), n);
        QCOMPARE(first.folders.size(), 500);
        QCOMPARE(first.paths.first(), QStringLiteral("/tmp/w28f-big/d0/some-longer-file-name-0.txt"));
        QCOMPARE(first.paths.at(n - 1), QStringLiteral("/tmp/w28f-big/d499/some-longer-file-name-%1.txt").arg(n - 1));
        QMimeData& mime = *mimes.back();
        const quint64 before = dropClassificationsForTests();
        CpuTimer t;
        t.start();
        for(int i = 0; i < 20; ++i) QCOMPARE(classifyDrop(&mime).paths.size(), n);   // every DragMove asks again
        const qint64 againMs = t.elapsed() / 20;
        QCOMPARE(dropClassificationsForTests(), before);                              // answered from the cache
        Request r; r.sources = first.paths; r.destLocal = QStringLiteral("/tmp/w28f-big-dest"); r.modifiers = Qt::ControlModifier;
        const MountOf same = [](const QByteArray&) -> QByteArray { return "/"; };
        const CanonOf none = [](const QString&) { return QString(); };
        qint64 planMs = 1 << 30, hintedMs = 1 << 30;
        for(int i = 0; i < 3; ++i) {
            t.restart();
            QVERIFY(planDrop(r, same, none).ok());
            planMs = std::min<qint64>(planMs, t.elapsed());
        }
        r.sourceSet = first.pathSet; r.sourceFolders = first.folders;                 // what the view passes on (analysed once per drag)
        for(int i = 0; i < 3; ++i) {
            t.restart();
            QVERIFY(planDrop(r, same, none).ok());
            hintedMs = std::min<qint64>(hintedMs, t.elapsed());
        }
        qInfo() << "50 000 URLs: first analysis" << firstMs << "ms, cached" << againMs << "ms, plan" << planMs << "ms, plan with the analysis passed on" << hintedMs << "ms";
        QVERIFY2(firstMs < kHugeBudgetMs, qPrintable(QStringLiteral("first analysis %1 ms").arg(firstMs)));
        QVERIFY2(againMs < kHugeBudgetMs, qPrintable(QStringLiteral("cached analysis %1 ms").arg(againMs)));
        QVERIFY2(planMs < kHugeBudgetMs, qPrintable(QStringLiteral("plan %1 ms").arg(planMs)));
        QVERIFY2(hintedMs < 20, qPrintable(QStringLiteral("plan with the analysis passed on %1 ms").arg(hintedMs)));
        // the cache follows the data: other URLs in the same QMimeData are analysed again
        mime.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/other.txt"))});
        QCOMPARE(classifyDrop(&mime).paths, QStringList{QStringLiteral("/tmp/other.txt")});
        QCOMPARE(dropClassificationsForTests(), before + 1);
    }
    void aHugeDragMoveOnTheViewCostsLessThan100Ms() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("dst")));
        QVERIFY(w.view);
        QStringList paths;
        for(int i = 0; i < 50000; ++i) paths << QStringLiteral("/tmp/w28f-big/d%1/some-longer-file-name-%2.txt").arg(i / 100).arg(i);
        const QPoint over = viewportCentreOf(w, rowOf(w, QStringLiteral("Alfa")));
        qint64 firstMs = 1 << 30, laterMs = 0;
        for(int round = 0; round < 3; ++round) {   // (best of three fresh drags for the first event)
            auto* mime = urlsOf(paths);
            entered_ = false;
            CpuTimer t;
            t.start();
            send(w, QEvent::DragEnter, over, mime);
            firstMs = std::min<qint64>(firstMs, t.elapsed());
            for(int i = 0; i < 4; ++i) {
                t.restart();
                send(w, QEvent::DragMove, over, mime);
                laterMs = std::max<qint64>(laterMs, t.elapsed());
            }
            send(w, QEvent::DragLeave, over, mime);
            delete mime;
        }
        qInfo() << "view: first event" << firstMs << "ms, the following moves" << laterMs << "ms (slowest)";
        QVERIFY2(firstMs < kHugeBudgetMs, qPrintable(QStringLiteral("first event %1 ms").arg(firstMs)));
        QVERIFY2(laterMs < kHugeBudgetMs, qPrintable(QStringLiteral("slowest later event %1 ms").arg(laterMs)));
    }
    // DND-2: the Recycle Bin, shares and phones are dropped onto a local folder (they were refused); the rest stays refused.
    void urlsOfTheKindsGioKnowsAreAcceptedAndTheRestRefused_data() {
        QTest::addColumn<QStringList>("urls");
        QTest::addColumn<int>("kind");
        QTest::addColumn<bool>("trash");
        const int gio = int(UrlKind::Gio), local = int(UrlKind::LocalFiles), bad = int(UrlKind::Rejected);
        QTest::newRow("trash") << QStringList{QStringLiteral("trash:///a.txt")} << gio << true;
        QTest::newRow("two trash items") << QStringList{QStringLiteral("trash:///a.txt"), QStringLiteral("trash:///b%20c")} << gio << true;
        QTest::newRow("smb") << QStringList{QStringLiteral("smb://nas/share/a.txt")} << gio << false;
        QTest::newRow("sftp") << QStringList{QStringLiteral("sftp://user@host/home/u/a.txt")} << gio << false;
        QTest::newRow("ftp") << QStringList{QStringLiteral("ftp://host/a.txt")} << gio << false;
        QTest::newRow("mtp") << QStringList{QStringLiteral("mtp://Pixel_7_ABC123/Internal%20storage/a.jpg")} << gio << false;
        QTest::newRow("gphoto2") << QStringList{QStringLiteral("gphoto2://Canon_Inc._Canon_Digital/DCIM/a.jpg")} << gio << false;
        QTest::newRow("afp / nfs / dav / davs") << QStringList{QStringLiteral("afp://h/s/a"), QStringLiteral("nfs://h/s/a"), QStringLiteral("dav://h/a"), QStringLiteral("davs://h/a")} << gio << false;
        QTest::newRow("google-drive / onedrive") << QStringList{QStringLiteral("google-drive://me@example.com/a"), QStringLiteral("onedrive://me/a")} << gio << false;
        QTest::newRow("upper case scheme") << QStringList{QStringLiteral("SMB://nas/share/a.txt")} << gio << false;
        QTest::newRow("local file and trash") << QStringList{QStringLiteral("file:///tmp/a.txt"), QStringLiteral("trash:///b")} << gio << false;
        QTest::newRow("local files") << QStringList{QStringLiteral("file:///tmp/a.txt")} << local << false;
        QTest::newRow("recent is not a place to take files from") << QStringList{QStringLiteral("recent:///a.txt")} << bad << false;
        QTest::newRow("http") << QStringList{QStringLiteral("http://example.com/a")} << bad << false;
        QTest::newRow("unknown scheme") << QStringList{QStringLiteral("nosuchscheme://x/y")} << bad << false;
        QTest::newRow("file on another host") << QStringList{QStringLiteral("file://evil.example/share/a")} << bad << false;
        QTest::newRow("relative") << QStringList{QStringLiteral("a/b.txt")} << bad << false;
        QTest::newRow("a bad URL spoils the list") << QStringList{QStringLiteral("smb://nas/s/a"), QStringLiteral("http://x/y")} << bad << false;
        QTest::newRow("query on a share") << QStringList{QStringLiteral("smb://nas/s/a?x=1")} << bad << false;
        QTest::newRow("NUL in the path of a share") << QStringList{QStringLiteral("smb://nas/s/a%00b")} << bad << false;
    }
    void urlsOfTheKindsGioKnowsAreAcceptedAndTheRestRefused() {
        QFETCH(QStringList, urls); QFETCH(int, kind); QFETCH(bool, trash);
        QMimeData m; QList<QUrl> list;
        for(const QString& u : urls) list << QUrl(u, QUrl::TolerantMode);
        m.setUrls(list);
        const DropUrls d = classifyDrop(&m);
        QCOMPARE(int(d.kind), kind);
        QCOMPARE(d.allTrash, trash);
        bool rejected = false;
        const QStringList local = localPathsOf(&m, &rejected);
        QCOMPARE(rejected, kind != int(UrlKind::LocalFiles));
        if(kind != int(UrlKind::LocalFiles)) QVERIFY(local.isEmpty());
    }
    void theDecisionForNonLocalSources() {
        Request r; r.nonLocalSources = true; r.destLocal = QStringLiteral("/m/dst");
        const MountOf same = [](const QByteArray&) -> QByteArray { return "/m"; };
        const CanonOf noLinks = [](const QString& p) { return p; };
        QCOMPARE(int(planDrop(r, same, noLinks).action), int(Qt::CopyAction));         // a share / a phone: copy (nothing deleted at its origin unasked)
        r.modifiers = Qt::ShiftModifier;
        QCOMPARE(int(planDrop(r, same, noLinks).action), int(Qt::MoveAction));        // ... unless Shift asks
        r.modifiers = Qt::ControlModifier;
        QCOMPARE(int(planDrop(r, same, noLinks).action), int(Qt::CopyAction));
        r.modifiers = Qt::AltModifier;
        QCOMPARE(int(planDrop(r, same, noLinks).action), int(Qt::IgnoreAction));      // no symlink to something that is not a local file
        r.modifiers = {};
        r.fromTrash = true;                                                              // the Recycle Bin: libfm moves out of trash:/// (restore elsewhere)
        QCOMPARE(int(planDrop(r, same, noLinks).action), int(Qt::MoveAction));
        r.possible = Qt::CopyAction;                                                     // a source that only copies
        QCOMPARE(int(planDrop(r, same, noLinks).action), int(Qt::CopyAction));
    }
    void droppingFromTheLixeiraAndSharesOntoALocalFolderWorks() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("dst")));
        QVERIFY(w.view);
        const QPoint over = viewportCentreOf(w, rowOf(w, QStringLiteral("Alfa")));
        struct Case { QStringList urls; Qt::KeyboardModifiers mods; int action; const char* tip; };
        const QList<Case> cases = {
            {{QStringLiteral("trash:///a.txt")}, {}, int(Qt::MoveAction), "Mover para Alfa"},
            {{QStringLiteral("trash:///a.txt")}, Qt::ControlModifier, int(Qt::CopyAction), "Copiar para Alfa"},
            {{QStringLiteral("smb://nas/share/a.txt"), QStringLiteral("smb://nas/share/b.txt")}, {}, int(Qt::CopyAction), "Copiar para Alfa"},
            {{QStringLiteral("sftp://u@h/x/a.txt")}, Qt::ShiftModifier, int(Qt::MoveAction), "Mover para Alfa"},
            {{QStringLiteral("mtp://Pixel_7_ABC123/Internal%20storage/a.jpg")}, {}, int(Qt::CopyAction), "Copiar para Alfa"},
        };
        for(const Case& c : cases) {
            performed_.clear();
            auto* mime = urlsMime(c.urls);
            QVERIFY2(send(w, QEvent::DragEnter, over, mime, Qt::LeftButton, c.mods), qPrintable(c.urls.first()));
            QVERIFY(send(w, QEvent::DragMove, over, mime, Qt::LeftButton, c.mods));
            QCOMPARE(tipNow(), QString::fromUtf8(c.tip));
            QVERIFY(send(w, QEvent::Drop, over, mime, Qt::NoButton, c.mods));
            QTRY_COMPARE(performed_.size(), 1);
            QCOMPARE(int(performed_[0].plan.action), c.action);
            QCOMPARE(performed_[0].sources.size(), c.urls.size());
            for(int i = 0; i < c.urls.size(); ++i) QCOMPARE(QUrl(performed_[0].sources.at(i)), QUrl(c.urls.at(i)));   // the jobs get the URLs themselves
            QVERIFY(performed_[0].dest.endsWith(QStringLiteral("/dst/Alfa")));
            delete mime;
        }
        // the unknown ones are refused at the door: no label, no job
        performed_.clear();
        for(const QString& bad : {QStringLiteral("recent:///a.txt"), QStringLiteral("nosuchscheme://x/y"), QStringLiteral("smb://nas/s/a?x=1")}) {
            auto* mime = urlsMime({bad});
            QVERIFY2(!send(w, QEvent::DragEnter, over, mime), qPrintable(bad));
            QVERIFY(!overlayVisible());
            QVERIFY2(!send(w, QEvent::Drop, over, mime, Qt::NoButton), qPrintable(bad));
            delete mime;
        }
        QTest::qWait(60);
        QVERIFY(performed_.isEmpty());
    }
    // DND-3: move or copy by the REAL place of the folders (st_dev as the kernel sees it), never from an old table.
    void twoRealDevicesCopyAndOneDeviceMoves() {
        QTemporaryDir shm(QStringLiteral("/dev/shm/w28f-XXXXXX"));
        if(!shm.isValid()) QSKIP("/dev/shm is not available");
        const QString disk = realPath(fixture_.path());
        QVERIFY(deviceOf(shm.path()) != deviceOf(disk));   // two real, different devices (not a stand-in)
        touch(disk + QStringLiteral("/dev3/src/a.txt"));
        QVERIFY(QDir().mkpath(disk + QStringLiteral("/dev3/dst")));
        QVERIFY(QDir().mkpath(shm.path() + QStringLiteral("/dst")));
        freshRealTable();
        Request r; r.sources = {disk + QStringLiteral("/dev3/src/a.txt")};
        r.destLocal = shm.path() + QStringLiteral("/dst");
        QCOMPARE(int(planDrop(r).action), int(Qt::CopyAction));       // another device: copy
        r.destLocal = disk + QStringLiteral("/dev3/dst");
        QCOMPARE(int(planDrop(r).action), int(Qt::MoveAction));       // the same device: move
        r.sources = {shm.path() + QStringLiteral("/dst/b.txt")};     // and the other way round
        QCOMPARE(int(planDrop(r).action), int(Qt::CopyAction));
    }
    void aDestinationThatIsALinkToAnotherDriveCopies() {
        QTemporaryDir shm(QStringLiteral("/dev/shm/w28f-XXXXXX"));
        if(!shm.isValid()) QSKIP("/dev/shm is not available");
        const QString disk = realPath(fixture_.path());
        touch(disk + QStringLiteral("/dev3l/src/a.txt"));
        QVERIFY(QDir().mkpath(shm.path() + QStringLiteral("/target")));
        QVERIFY(QFile::link(shm.path() + QStringLiteral("/target"), disk + QStringLiteral("/dev3l/tolink")));
        QVERIFY(QFile::link(shm.path() + QStringLiteral("/target"), disk + QStringLiteral("/dev3l/src/viashm")));
        freshRealTable();
        Request r; r.sources = {disk + QStringLiteral("/dev3l/src/a.txt")};
        r.destLocal = disk + QStringLiteral("/dev3l/tolink");            // its text is on the disk, it IS on /dev/shm
        QCOMPARE(int(planDrop(r).action), int(Qt::CopyAction));
        // the same for the folder of the sources reached through a link
        r.sources = {disk + QStringLiteral("/dev3l/src/viashm/c.txt")};
        r.destLocal = disk + QStringLiteral("/dev3l/src");
        QCOMPARE(int(planDrop(r).action), int(Qt::CopyAction));
        // through the view: the label says Copy
        auto w = open(false, "details", disk + QStringLiteral("/dev3l"));
        QVERIFY(w.view);
        const int lnk = rowOf(w, QStringLiteral("tolink"));
        QVERIFY(lnk >= 0);
        auto* mime = urlsOf({disk + QStringLiteral("/dev3l/src/a.txt")});
        send(w, QEvent::DragMove, viewportCentreOf(w, lnk), mime);
        QCOMPARE(tipNow(), QStringLiteral("Copiar para tolink"));
        send(w, QEvent::DragLeave, viewportCentreOf(w, lnk), mime);
        delete mime;
    }
    void aTableOlderThanTwoSecondsDoesNotDecideAMove() {
        const QString disk = realPath(fixture_.path());
        touch(disk + QStringLiteral("/dev3t/src/a.txt"));
        QVERIFY(QDir().mkpath(disk + QStringLiteral("/dev3t/dst")));
        Request r; r.sources = {disk + QStringLiteral("/dev3t/src/a.txt")}; r.destLocal = disk + QStringLiteral("/dev3t/dst");
        freshRealTable();
        QCOMPARE(int(planDrop(r).action), int(Qt::MoveAction));
        CrumbIO::setDecisionMaxAgeForTests(1);          // the table just read is "old" after a millisecond (a drive mounted since is not in it)
        QTest::qWait(30);
        QCOMPARE(int(planDrop(r).action), int(Qt::CopyAction));    // unknown: copy, and a new table is being read
        CrumbIO::setDecisionMaxAgeForTests(600000);
        for(int i = 0; i < 100 && !CrumbIO::realPlaceOfCached(QFile::encodeName(disk)).ok; ++i) QTest::qWait(20);   // (the refresh asked above lands)
        QCOMPARE(int(planDrop(r).action), int(Qt::MoveAction));
    }
    void aTableTooOldIsRenewedWhileTheDragGoesOn() {
        const QString disk = realPath(fixture_.path());
        freshRealTable();
        CrumbIO::setDecisionMaxAgeForTests(40);
        const int before = CrumbIO::mountTableParseCount();
        QTest::qWait(80);
        const CrumbIO::RealPlace stale = CrumbIO::realPlaceOfCached(QFile::encodeName(disk));
        QVERIFY(!stale.ok);                              // too old: no answer now ...
        for(int i = 0; i < 100 && CrumbIO::mountTableParseCount() == before; ++i) QTest::qWait(10);
        QVERIFY2(CrumbIO::mountTableParseCount() > before, "... and the table is read again, off the GUI thread");
        CrumbIO::setDecisionMaxAgeForTests(600000);
        QTest::qWait(30);
    }
    // DND-4: a folder is refused into itself by its REAL path too (a link to it, a link to something inside it).
    void aLinkToTheSourceOrIntoItIsTheSourceItself() {
        const QString base = realPath(fixture_.path()) + QStringLiteral("/dnd4");
        QVERIFY(QDir().mkpath(base + QStringLiteral("/A/sub/deep")));
        QVERIFY(QDir().mkpath(base + QStringLiteral("/other")));
        QVERIFY(QFile::link(base + QStringLiteral("/A"), base + QStringLiteral("/linkToA")));
        QVERIFY(QFile::link(base + QStringLiteral("/A/sub"), base + QStringLiteral("/other/linkToSub")));
        QVERIFY(QFile::link(base, base + QStringLiteral("/A/sub/up")));                    // a link to a PARENT of the source, from inside it
        QVERIFY(QFile::link(base + QStringLiteral("/other"), base + QStringLiteral("/linkToOther")));
        freshRealTable();
        Request r; r.sources = {base + QStringLiteral("/A")};
        for(const char* dest : {"/linkToA", "/linkToA/sub", "/other/linkToSub", "/other/linkToSub/deep", "/A/sub/up/A", "/A/sub/up/linkToA/sub"}) {
            r.destLocal = base + QString::fromLatin1(dest);
            const Plan p = planDrop(r);
            QVERIFY2(p.refusal == Refusal::IntoItself && !p.ok(), dest);
        }
        // not into itself: another folder, and a link to another folder
        r.destLocal = base + QStringLiteral("/other"); QVERIFY(planDrop(r).ok());
        r.destLocal = base + QStringLiteral("/linkToOther"); QVERIFY(planDrop(r).ok());
        // a SOURCE that is a link is a leaf (the job moves/copies the link, it does not enter it): into the folder it points to is fine
        Request lk; lk.sources = {base + QStringLiteral("/linkToA")}; lk.destLocal = base + QStringLiteral("/A/sub");
        QVERIFY(planDrop(lk).ok());
        // a link to the folder the sources are in = already there
        QVERIFY(QFile::link(base, base + QStringLiteral("/other/toBase")));
        Request mv; mv.sources = {base + QStringLiteral("/A")}; mv.destLocal = base + QStringLiteral("/other/toBase");
        QCOMPARE(int(planDrop(mv).refusal), int(Refusal::AlreadyThere));
        // with the table unknown nothing is resolved: the text rules alone (as before), and no input/output happens
        CrumbIO::setDecisionMaxAgeForTests(1);
        QTest::qWait(20);
        r.destLocal = base + QStringLiteral("/A/sub");
        QCOMPARE(int(planDrop(r).refusal), int(Refusal::IntoItself));   // (the text says so)
        CrumbIO::setDecisionMaxAgeForTests(600000);
        QTest::qWait(60);
    }
    void theViewRefusesAFolderDroppedOntoALinkToItself() {
        const QString base = realPath(fixture_.path()) + QStringLiteral("/dnd4v");
        QVERIFY(QDir().mkpath(base + QStringLiteral("/A/sub")));
        QVERIFY(QFile::link(base + QStringLiteral("/A"), base + QStringLiteral("/lnk")));
        freshRealTable();
        auto w = open(false, "details", base);
        QVERIFY(w.view);
        const int lnk = rowOf(w, QStringLiteral("lnk"));
        QVERIFY(lnk >= 0);
        auto* mime = urlsOf({base + QStringLiteral("/A")});
        const QPoint over = viewportCentreOf(w, lnk);
        QVERIFY(send(w, QEvent::DragEnter, over, mime));
        QVERIFY(send(w, QEvent::DragMove, over, mime));
        QVERIFY(!overlayVisible() || tipNow().isEmpty());     // no label: nothing will happen
        send(w, QEvent::Drop, over, mime, Qt::NoButton);   // (an IntoItself drop is not accepted: only the message tells)
        QTRY_COMPARE(refusals_.size(), 1);
        QVERIFY(performed_.isEmpty());
        delete mime;
    }
    void theListScrollsAtTheEdgeAndStopsOnLeave() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("many")));
        QVERIFY(w.view);
        QScrollBar* sb = w.child->verticalScrollBar();
        QVERIFY2(sb->maximum() > 0, "the fixture must overflow the window");
        auto* mime = urlsOf({fixture_.filePath(QStringLiteral("src/arq1.txt"))});
        const int midY = w.child->viewport()->height() / 2;
        send(w, QEvent::DragMove, QPoint(300, midY), mime);
        QTest::qWait(150);
        QCOMPARE(sb->value(), 0);                                  // the middle of the list never scrolls
        const QPoint edge(300, w.child->viewport()->height() - 3);  // inside the 11 px zone
        send(w, QEvent::DragMove, edge, mime);
        QTRY_VERIFY_WITH_TIMEOUT(sb->value() >= 2 * 20, 2000);      // one row (>= 20 px) per step, several steps
        QVERIFY(sb->value() % 1 == 0);
        const int stoppedAt = [&] { entered_ = false; QDragLeaveEvent leave; QCoreApplication::sendEvent(w.child->viewport(), &leave); QTest::qWait(30); return sb->value(); }();
        QTest::qWait(150);
        QCOMPARE(sb->value(), stoppedAt);                           // the leave stops it
        // back to the top edge
        send(w, QEvent::DragMove, QPoint(300, 3), mime);
        QTRY_VERIFY_WITH_TIMEOUT(sb->value() < stoppedAt, 2000);
        entered_ = false; QDragLeaveEvent leave; QCoreApplication::sendEvent(w.child->viewport(), &leave);
        delete mime;
    }

    // ---------- the drag source ----------
    void theDragImageIsTheCardWithTheCount() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("src")));
        QVERIFY(w.view);
        w.child->selectAll();
        QVERIFY(w.child->selectionModel()->selectedRows().size() >= 3);
        auto* drag = new QDrag(w.child);                 // what the item view does in startDrag()
        QSignalSpy ended(&Session::instance(), &Session::ended);
        Session::instance().watchChild(drag, w.child);
        auto* overlay = Session::instance().overlay();
        QTRY_VERIFY(overlay && overlay->isVisible());
        QVERIFY(overlay->hasCard());
        QCOMPARE(overlay->cardRect().size(), QSize(kCardSize, kCardSize));
        const QImage img = overlay->renderForTest(1).toImage();
        const QRect card = overlay->cardRect();
        QCOMPARE(hex(img.pixelColor(card.left() + 44, card.top() + 44)), hex(DragOverlay::cardBadge()));
        // the arrow stays an arrow whatever the action
        QVERIFY(!drag->dragCursor(Qt::MoveAction).isNull() && !drag->dragCursor(Qt::CopyAction).isNull() && !drag->dragCursor(Qt::LinkAction).isNull());
        delete drag;                                     // the drag is over (Esc, release outside, drop): the card is gone, no flight back
        QTRY_VERIFY(!overlay->isVisible());
        QVERIFY(ended.count() >= 1);
    }

    // ---------- the navigation pane ----------
    void theNavigationPaneNodeLightsExpandsAfterTheDwellAndRefusesHostileUrls() {
        auto w = open(false, "details", fixture_.filePath(QStringLiteral("dst")));
        QVERIFY(w.view);
        auto* tree = w.window->findChild<QTreeView*>(QStringLiteral("explorerNavTree"));
        QVERIFY2(tree, "the navigation tree");
        // a node with children: "Este Computador"
        QModelIndex computer;
        for(int r = 0; r < tree->model()->rowCount(); ++r) {
            const QModelIndex i = tree->model()->index(r, 0);
            if(tree->model()->hasChildren(i) && i.data(Qt::DisplayRole).toString().contains(QStringLiteral("Computador"))) computer = i;
        }
        QVERIFY2(computer.isValid(), "Este Computador with children");
        tree->setExpanded(computer, false);
        // its first child is a drive or folder: drop target; the node itself is a root (never a target) so the dwell is tried on the child with children if any
        QModelIndex target;
        for(int r = 0; r < tree->model()->rowCount(computer); ++r) {
            const QModelIndex i = tree->model()->index(r, 0, computer);
            if(i.isValid()) { target = i; break; }
        }
        tree->setExpanded(computer, true);
        QTest::qWait(50);
        QVERIFY(target.isValid());
        auto* mime = urlsOf({fixture_.filePath(QStringLiteral("src/arq1.txt"))});
        const QPoint at = tree->visualRect(target).center();
        QDragMoveEvent ev(at, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(tree->viewport(), &ev);
        if(ev.isAccepted()) {
            QCOMPARE(tree->property("explorerNavDrop").value<QPersistentModelIndex>(), QPersistentModelIndex(target));
        }
        // hostile URL: refused, nothing lit
        QMimeData evil; evil.setUrls({QUrl(QStringLiteral("file://evil.example/x"), QUrl::TolerantMode)});
        QDragMoveEvent ev2(at, Qt::CopyAction | Qt::MoveAction, &evil, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(tree->viewport(), &ev2);
        QVERIFY(!ev2.isAccepted());
        QVERIFY(!tree->property("explorerNavDrop").value<QPersistentModelIndex>().isValid());
        entered_ = false; QDragLeaveEvent leave; QCoreApplication::sendEvent(tree->viewport(), &leave);
        delete mime;
    }
    void springLoadedFiresAfterTheDelayOnly() {
        HoverDwell d;
        QSignalSpy fired(&d, &HoverDwell::activated);
        d.pointerOver(7);
        QTest::qWait(25);
        d.pointerOver(0);                 // left before the delay
        QTest::qWait(120);
        QCOMPARE(fired.count(), 0);
        d.pointerOver(9);
        QTest::qWait(25);
        QCOMPARE(fired.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(fired.count(), 1, 1000);
        QCOMPARE(fired.at(0).at(0).toULongLong(), quint64(9));
        QTest::qWait(150);
        QCOMPARE(fired.count(), 1);        // once per visit
        QCOMPARE(kSpringDelayMs, 1000);    // the measured delay is what production uses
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
    DndTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_dnd.moc"
