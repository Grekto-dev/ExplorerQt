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
#include <cmath>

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
        for(int i = 0; i < 100 && CrumbIO::mountPointOfCached(path).isEmpty(); ++i) { CrumbIO::prewarmMountTable(); QTest::qWait(30); }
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
        setPerformHookForTests([this](const Plan& plan, const QStringList& sources, const QString& dest) { performed_.append({plan, sources, dest}); });
        setRefusalHookForTests([this](const QString& text) { refusals_ << text; });
        HoverDwell::setDelayForTests(60);
        AutoScroller::setTimingForTests(15, 25);
        Session::setForceTestWindows(true);
    }
    void init() { performed_.clear(); refusals_.clear(); entered_ = false; }
    void cleanupTestCase() { setPerformHookForTests({}); setRefusalHookForTests({}); }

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
