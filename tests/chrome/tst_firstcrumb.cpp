// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The FIRST ITEM of the address bar (icon + its chevron + the start of the first crumb's text) must sit at the same x in every kind of folder:
// the virtual places (Lixeira, Rede, Início, Este Computador) and the folders of the file system (home, a sub-folder, /mnt, the root, a remote
// host, a long collapsed path, a few and many crumbs). Windows (VM, address-bar-by-folder.md, address-bar-start.md): the geometry is the SAME in every
// folder, only the glyph changes: `FirstCrumbStackPanel` = icon 16x16 at +13, chevron plate 26x24 at +38 (ink 5x8 at +51), label at +64.
// docs/fidelity/address-first-crumb.md. FIRSTCRUMB_TABLE=<file> appends one row per measurement (the table of the doc).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "explorerbreadcrumb.h"
#include "exploreraddressicon.h"
#include <QtTest>
#include <QScrollBar>
#include <QLineEdit>
#include <QDir>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QToolButton>
#include <QImage>
#include <QPainter>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>
#include <csignal>

using namespace Qt::StringLiterals;

namespace {
QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
int worst(const QColor& a, const QColor& b) { return qMax(qAbs(a.red() - b.red()), qMax(qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue()))); }

// One measurement of the first item: x of the ink groups (physical px counted from the left edge of the address box).
struct First {
    QString where;
    bool dark = false;
    double dpr = 1;
    int box = 0;                    // physical x of the box's left edge in the grab
    int iconL = -1, iconR = -1;     // ink of the icon
    int chevL = -1, chevR = -1;     // ink of the chevron that follows it
    int textL = -1;                 // ink of the first letter of the text after it
    int chevT = -1, chevB = -1;     // vertical ink of the chevron
    int iconT = -1, iconB = -1;
    int segW = -1;                  // logical width of the first crumb button
    QString firstText;              // the first letter drawn after the chevron
    bool ok() const { return iconL >= 0 && chevL >= 0 && textL >= 0; }
};
}   // namespace

class FirstCrumbTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{QFileInfo(u"/dev/shm"_s).isWritable() ? u"/dev/shm/fc-XXXXXX"_s : QDir::tempPath() + u"/fc-XXXXXX"_s};   // short: the crumbs of the fixtures must not scroll
    QString shots_ = qEnvironmentVariable("FIRSTCRUMB_SHOTS");
    QString table_ = qEnvironmentVariable("FIRSTCRUMB_TABLE");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    double dpr_ = 1;

    QString dir(const QString& rel) const { return root_.filePath(rel); }
    static Fm::FilePath pathOf(const QString& where) {
        return where.startsWith(u'/') ? Fm::FilePath::fromLocalPath(where.toUtf8().constData()) : Fm::FilePath::fromUri(where.toUtf8().constData());
    }
    // `where` may be a place, a local path, or `remote:<uri>` (the bar shows a path that the window never opens)
    WinPtr openAt(bool dark, const QString& where, int width = 1280) {
        QApplication::setPalette(paletteFor(dark));
        WinPtr w(new PCManFM::MainWindow(pathOf(where)));
        w->resize(width, 700); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        dpr_ = w->devicePixelRatioF();
        return w;
    }
    static Fm::PathBar* barOf(PCManFM::MainWindow* w) { return w->findChild<Fm::PathBar*>(); }
    static QToolButton* firstSeg(PCManFM::MainWindow* w) {
        auto* layout = barOf(w)->findChild<QScrollArea*>()->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) return b;
        return nullptr;
    }
    static QList<QToolButton*> segmentsOf(PCManFM::MainWindow* w) {
        QList<QToolButton*> out;
        auto* layout = barOf(w)->findChild<QScrollArea*>()->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) out << b;
        return out;
    }
    static QWidget* boxOf(PCManFM::MainWindow* w) {
        for(auto* c : w->findChildren<QWidget*>(u"explorerAddress"_s)) if(!qobject_cast<QLineEdit*>(c) && c->isVisible()) return c;
        return nullptr;
    }
    static void park(PCManFM::MainWindow* w) {
        QTest::mouseMove(w->windowHandle(), QPoint(700, 420)); QTest::mouseMove(w->windowHandle(), QPoint(720, 430)); QTest::qWait(60);
    }
    void shot(const QImage& im, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        im.save(shots_ + u'/' + name + u".png"_s);
    }

    // The ink groups of the row of the first item. Columns of the band around the box's vertical centre that differ from the box's own
    // colour; a gap of >= 4 logical px separates the groups (icon | chevron | text).
    First measure(PCManFM::MainWindow* w, const QString& where, bool dark, const QString& shotName = QString(), bool toStart = false) {
        First f; f.where = where; f.dark = dark; f.dpr = dpr_;
        auto* box = boxOf(w); auto* seg = firstSeg(w);
        if(!box || !seg) return f;
        if(toStart) { barOf(w)->findChild<QScrollArea*>()->horizontalScrollBar()->setValue(0); QTest::qWait(150); }
        park(w);
        QCoreApplication::processEvents();
        const QImage im = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QPoint o = box->mapTo(w, QPoint());
        f.box = qRound(o.x() * dpr_);
        f.segW = seg->width();
        // a bar that overflows shows the "…" button at its start (28 px): the first item is measured from its right edge
        auto* more = barOf(w)->findChild<QToolButton*>(u"explorerPathMore"_s);
        const int moreW = more && more->isVisible() ? more->width() : 0;
        f.box += qRound(moreW * dpr_);
        const int cy = qRound((o.y() + box->height() / 2.0) * dpr_), half = qRound(9 * dpr_);
        const QColor bg = im.pixelColor(f.box + qRound(3 * dpr_), cy);
        const int gap = qRound(4 * dpr_);
        QList<QPair<int, int>> groups;
        int last = -1000, start = -1;
        const int xEnd = qMin(im.width(), f.box + qRound(220 * dpr_));
        for(int x = f.box; x < xEnd; ++x) {
            bool ink = false;
            for(int y = cy - half; y <= cy + half && !ink; ++y) ink = worst(QColor(im.pixel(x, y)), bg) > 40;
            if(!ink) continue;
            if(start < 0) start = x;
            else if(x - last > gap) { groups << qMakePair(start, last); start = x; }
            last = x;
        }
        if(start >= 0) groups << qMakePair(start, last);
        const auto rows = [&](const QPair<int, int>& g, int& top, int& bottom) {
            top = 1 << 30; bottom = -1;
            for(int y = cy - qRound(14 * dpr_); y <= cy + qRound(14 * dpr_); ++y)
                for(int x = g.first; x <= g.second; ++x)
                    if(worst(QColor(im.pixel(x, y)), bg) > 40) { top = qMin(top, y); bottom = qMax(bottom, y); }
            top -= cy; bottom -= cy;
        };
        if(groups.size() >= 1) { f.iconL = groups[0].first - f.box; f.iconR = groups[0].second - f.box; rows(groups[0], f.iconT, f.iconB); }
        if(groups.size() >= 2) { f.chevL = groups[1].first - f.box; f.chevR = groups[1].second - f.box; rows(groups[1], f.chevT, f.chevB); }
        if(groups.size() >= 3) f.textL = groups[2].first - f.box;
        if(!shotName.isEmpty()) shot(im.copy(QRect(f.box - qRound(8 * dpr_), cy - qRound(24 * dpr_), qRound(420 * dpr_), qRound(48 * dpr_))), shotName);
        return f;
    }
    void record(const First& f, const QString& label = QString()) {
        if(table_.isEmpty()) return;
        QFile out(table_);
        if(!out.open(QIODevice::WriteOnly | QIODevice::Append)) return;
        out.write(qPrintable(u"%1|%2|%3|icon %4..%5 (y %6..%7)|chev %8..%9 (y %10..%11)|text %12|seg %13\n"_s
                             .arg(label.isEmpty() ? f.where : label, f.dark ? u"dark"_s : u"light"_s, QString::number(f.dpr)).arg(f.iconL).arg(f.iconR).arg(f.iconT).arg(f.iconB)
                             .arg(f.chevL).arg(f.chevR).arg(f.chevT).arg(f.chevB).arg(f.textL).arg(f.segW)));
    }

    // ---- the table: every kind of folder the app opens ----
    struct Nature { QString name, where; int kind; int width; };   // kind: 0 monitor, 1 globe+monitor, 2 house (the glyph only changes the ink of the icon)
    QList<Nature> natures() const {
        QString deep = u"long"_s;
        for(int i = 0; i < 14; ++i) deep += u"/segmento-comprido-numero-"_s + QString::number(i);
        return {
            {u"trash"_s, u"trash:///"_s, 0, 1280}, {u"network"_s, u"network:///"_s, 1, 1280}, {u"home-page"_s, u"home:///"_s, 2, 1280}, {u"computer"_s, u"computer:///"_s, 0, 1280},
            {u"home-folder"_s, QDir::homePath(), 2, 1280}, {u"subfolder"_s, dir(u"a/b"_s), 0, 1280}, {u"mnt"_s, u"/mnt"_s, 0, 1280}, {u"root"_s, u"/"_s, 0, 1280},
            {u"sftp"_s, u"sftp://host.invalid/srv/dados"_s, 1, 1280}, {u"few-crumbs"_s, u"/usr"_s, 0, 1280}, {u"many-crumbs"_s, dir(u"a/b/c/d/e/f/g"_s), 0, 1280},
            {u"long-collapsed"_s, dir(deep), 0, 900}};
    }
private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        QVERIFY(QDir().mkpath(dir(u"a/b/c/d/e/f/g"_s)));
        QString deep = u"long"_s;
        for(int i = 0; i < 14; ++i) deep += u"/segmento-comprido-numero-"_s + QString::number(i);
        QVERIFY(QDir().mkpath(dir(deep)));
    }
    void cleanup() { QApplication::setPalette(paletteFor(false)); QCoreApplication::processEvents(); }

    void theFirstItemIsAtTheSameXInEveryFolder_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void theFirstItemIsAtTheSameXInEveryFolder() {
        QFETCH(bool, dark);
        const double tol = qFuzzyCompare(qApp->devicePixelRatio(), 1.0) ? 0 : 1;   // physical px: exact at 100 %, one device pixel of rounding at 150 % / 200 %
        struct Row { Nature n; First f; };
        QList<Row> rows;
        for(const Nature& n : natures()) {
            auto w = openAt(dark, n.where, n.width);
            Row r; r.n = n;
            r.f = measure(w.get(), n.where, dark, n.name + u"-"_s + (dark ? u"dark"_s : u"light"_s), n.name == u"long-collapsed"_s);
            record(r.f, n.name);
            if(n.name != u"root"_s) QVERIFY2(r.f.ok(), qPrintable(u"no icon + chevron + text for "_s + n.name));
            else QVERIFY2(r.f.iconL >= 0 && r.f.chevL >= 0 && r.f.textL < 0, "the root: icon and chevron only");
            rows << r;
        }
        const double dpr = rows.first().f.dpr;
        const auto at = [&](const QString& name) -> const Row& { for(const Row& r : rows) if(r.n.name == name) return r; return rows.first(); };
        const Row& ref = at(u"trash"_s);
        QStringList problems;
        const auto near = [&](int a, int b) { return qAbs(a - b) <= tol; };
        for(const Row& r : rows) {
            const First& f = r.f;
            if(!near(f.chevL, ref.f.chevL) || !near(f.chevR, ref.f.chevR)) problems << u"%1: chevron ink x %2..%3, want %4..%5 (as in the Lixeira)"_s.arg(r.n.name).arg(f.chevL).arg(f.chevR).arg(ref.f.chevL).arg(ref.f.chevR);
            if(!near(f.chevT, ref.f.chevT) || !near(f.chevB, ref.f.chevB)) problems << u"%1: chevron ink y %2..%3, want %4..%5"_s.arg(r.n.name).arg(f.chevT).arg(f.chevB).arg(ref.f.chevT).arg(ref.f.chevB);
            // the first letter's own left bearing moves its ink by up to one logical pixel (R, N, H, T, d, m, s, u all differ): the text is compared at that tolerance
            if(r.n.name != u"root"_s && qAbs(f.textL - ref.f.textL) > qCeil(dpr))
                problems << u"%1: the text starts at %2, want %3 +-%4 (as in the Lixeira)"_s.arg(r.n.name).arg(f.textL).arg(ref.f.textL).arg(qCeil(dpr));
            // the glyphs of one shape are the same picture: the same ink; the three shapes sit in the same 16 px cell
            for(const Row& o : rows) {
                if(&o == &r || o.n.kind != r.n.kind || o.n.name > r.n.name) continue;
                if(!near(f.iconL, o.f.iconL) || !near(f.iconR, o.f.iconR) || !near(f.iconT, o.f.iconT) || !near(f.iconB, o.f.iconB))
                    problems << u"%1: icon ink x %2..%3 y %4..%5, as %6 it is x %7..%8 y %9..%10"_s.arg(r.n.name).arg(f.iconL).arg(f.iconR).arg(f.iconT).arg(f.iconB).arg(o.n.name).arg(o.f.iconL).arg(o.f.iconR).arg(o.f.iconT).arg(o.f.iconB);
            }
            // Windows (FirstCrumbStackPanel): the icon's cell is 16x16 at +13 and centred on the bar; the chevron is 5x8 of ink, centred at +50.5
            const double cell0 = 13 * dpr, cell1 = 29 * dpr;
            if(f.iconL < cell0 - tol || f.iconR + 1 > cell1 + tol || f.iconR - f.iconL + 1 < 10 * dpr) problems << u"%1: icon ink x %2..%3 is not inside the 16 px cell at +13"_s.arg(r.n.name).arg(f.iconL).arg(f.iconR);
            if(qAbs((f.iconT + f.iconB) / 2.0 / dpr) > 2.0) problems << u"%1: icon not centred on the bar (y %2..%3)"_s.arg(r.n.name).arg(f.iconT).arg(f.iconB);
            if(r.n.name != u"root"_s && qAbs(f.textL / dpr - 74) > 1.5) problems << u"%1: the text starts at +%2, Windows: +74 (label at +64, 9 px of room, 1 px of bearing)"_s.arg(r.n.name).arg(f.textL / dpr);
            const double cc = (f.chevL + f.chevR + 1) / 2.0 / dpr;
            if(qAbs(cc - 50.5) > 1.0 || qAbs((f.chevR - f.chevL + 1) / dpr - 5) > 1.5 || qAbs((f.chevB - f.chevT + 1) / dpr - 8) > 1.5)
                problems << u"%1: chevron ink %2..%3 (centre %4, %5x%6 px), Windows: 5x8 centred at +50.5"_s.arg(r.n.name).arg(f.chevL).arg(f.chevR).arg(cc).arg(f.chevR - f.chevL + 1).arg(f.chevB - f.chevT + 1);
        }
        QVERIFY2(problems.isEmpty(), qPrintable(u"\n"_s + problems.join(u'\n')));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config{QFileInfo(u"/dev/shm"_s).isWritable() ? u"/dev/shm/fcc-XXXXXX"_s : QDir::tempPath() + u"/fcc-XXXXXX"_s};
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"first-crumb-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    PCManFM::ExplorerAddressIcon::setSilhouetteInFluentOverride(true);
    FirstCrumbTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_firstcrumb.moc"
