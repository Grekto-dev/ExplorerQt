// SPDX-License-Identifier: GPL-2.0-or-later
// Transfer dialog: speed graph, formats, window modes, themes, conflict/error pages (phase 8, wave 5 item D).
// Every number below was read from the Windows 11 copy dialog captured on the VM (docs/fidelity/transfer-dialog.md); where a value was
// not measured the test says so. Pixel tests tolerate +-1 px in position and the declared colour tolerance only where noted.
#include "explorerconflictdialog.h"
#include "explorerdialogchrome.h"
#include "explorerspeedgraph.h"
#include "explorertransferdialog.h"
#include "explorertransferformat.h"

#include <QAccessible>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMap>
#include <QWheelEvent>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QAbstractButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTranslator>
#include <QPointer>
#include <QTest>
#include <QTimer>
#include <fcntl.h>
#include <functional>
#include <gio/gio.h>
#include <clocale>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

using ExplorerTransferFormat::count;
using ExplorerTransferFormat::dataSize;
using ExplorerTransferFormat::items;
using ExplorerTransferFormat::remaining;
using ExplorerTransferFormat::remainingLine;
using ExplorerTransferFormat::speed;

namespace {
constexpr double KiB = 1024.0, MiB = 1024.0 * 1024.0, GiB = 1024.0 * 1024.0 * 1024.0;

// A translator that tags every message it is asked about with its context: what reaches the screen through tr() carries the tag.
class TagTranslator : public QTranslator {
public:
    QString translate(const char* context, const char* source, const char*, int) const override {
        return QStringLiteral("<%1>%2").arg(QString::fromUtf8(context), QString::fromUtf8(source));
    }
    bool isEmpty() const override { return false; }
};

struct DialogFixture {
    QTemporaryDir root;
    Fm::FilePathList sources;
    std::unique_ptr<Fm::FileOperation> operation;
    std::unique_ptr<ExplorerTransferDialog> dialog;
    explicit DialogFixture(const QString& name = QStringLiteral("grande-2g5.bin")) {
        QDir().mkpath(root.filePath(QStringLiteral("src")));
        QDir().mkpath(root.filePath(QStringLiteral("dst1")));
        const QString src = root.filePath(QStringLiteral("src/") + name);
        QFile f(src);
        if(f.open(QIODevice::WriteOnly)) { f.write("x"); f.close(); }
        sources.push_back(Fm::FilePath::fromLocalPath(src.toLocal8Bit().constData()));
        operation = std::make_unique<Fm::FileOperation>(Fm::FileOperation::Copy, sources);
        dialog.reset(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(operation.get())));
        if(!dialog) return;
        dialog->setSourceFiles(sources);
        dialog->setDestPath(Fm::FilePath::fromLocalPath(root.filePath(QStringLiteral("dst1")).toLocal8Bit().constData()));
        dialog->setCurFile(src);
        dialog->setPrepared();
    }
    template<typename T> T* child(const char* name) const { return dialog->findChild<T*>(QString::fromLatin1(name)); }
};

// Source and destination trees for the conflict tests: every path is relative to the temp root; `sourcesTopLevel` are the items of the copy.
struct ConflictFixture {
    QTemporaryDir root;
    Fm::FilePathList sources;
    std::unique_ptr<Fm::FileOperation> operation;
    std::unique_ptr<ExplorerTransferDialog> dialog;
    ConflictFixture(const QStringList& sourceFiles, const QStringList& destFiles, const QStringList& sourcesTopLevel) {
        const auto write = [&](const QString& rel, const char* content) {
            QDir().mkpath(QFileInfo(root.filePath(rel)).absolutePath());
            QFile f(root.filePath(rel));
            if(f.open(QIODevice::WriteOnly)) { f.write(content); f.close(); }
        };
        QDir().mkpath(root.filePath(QStringLiteral("dst1")));
        for(const QString& f : sourceFiles) write(QStringLiteral("src/") + f, "new");
        for(const QString& f : destFiles) write(QStringLiteral("dst1/") + f, "old");
        for(const QString& t : sourcesTopLevel) sources.push_back(Fm::FilePath::fromLocalPath(root.filePath(QStringLiteral("src/") + t).toLocal8Bit().constData()));
        operation = std::make_unique<Fm::FileOperation>(Fm::FileOperation::Copy, sources);
        dialog.reset(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(operation.get())));
        dialog->setSourceFiles(sources);
        dialog->setDestPath(Fm::FilePath::fromLocalPath(root.filePath(QStringLiteral("dst1")).toLocal8Bit().constData()));
        dialog->setPrepared();
    }
    Fm::FileInfo info(const QString& rel) const {
        const Fm::FilePath p = Fm::FilePath::fromLocalPath(root.filePath(rel).toLocal8Bit().constData());
        GFileInfo* gi = g_file_query_info(p.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
        return Fm::FileInfo(Fm::GFileInfoPtr{gi, false}, p, p.parent());
    }
    // What the engine receives when libfm finds `rel` in both places.
    Fm::FileOperationJob::FileExistsAction ask(const QString& rel) {
        Fm::FilePath newDest;
        return dialog->askRename(info(QStringLiteral("src/") + rel), info(QStringLiteral("dst1/") + rel), newDest);
    }
};

// Runs `act` on the next conflict/error page that is shown (the page is modal, exec() blocks the caller: the driver is a timer in
// that nested loop). Keys go to the widget that has the focus, as a real keyboard does.
QTimer* drivePage(std::function<void(ExplorerConflictDialog*)> act) {
    auto* t = new QTimer(qApp);
    t->setInterval(5);
    QObject::connect(t, &QTimer::timeout, t, [t, act] {
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* d = qobject_cast<ExplorerConflictDialog*>(w); d && d->isVisible()) {
                t->stop();
                t->deleteLater();
                act(d);
                return;
            }
    });
    t->start();
    return t;
}
void press(ExplorerConflictDialog* d, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QWidget* target = d->focusWidget() ? d->focusWidget() : d;
    QTest::keyClick(target, Qt::Key(key), mods);
}
// Same for the comparison list (a different dialog class): `act` runs on the next list that is shown.
QTimer* driveList(std::function<void(ExplorerConflictListDialog*)> act) {
    auto* t = new QTimer(qApp);
    t->setInterval(5);
    QObject::connect(t, &QTimer::timeout, t, [t, act] {
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* d = qobject_cast<ExplorerConflictListDialog*>(w); d && d->isVisible()) {
                t->stop();
                t->deleteLater();
                act(d);
                return;
            }
    });
    t->start();
    return t;
}
// A key to whatever has the focus in the list page, as a real keyboard does (the page has finished opening: focus rings are live).
void pressList(ExplorerConflictListDialog* d, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QWidget* target = d->focusWidget() ? d->focusWidget() : d;
    QTest::keyClick(target, Qt::Key(key), mods);
}
QString focusName(const ExplorerConflictListDialog* d) { return d->focusWidget() ? d->focusWidget()->objectName() : QString(); }
// Tab until `name` has the focus (at most one lap).
bool tabTo(ExplorerConflictListDialog* d, const char* name) {
    for(int i = 0; i < 10; ++i) {
        if(focusName(d) == QLatin1String(name)) return true;
        pressList(d, Qt::Key_Tab);
    }
    return focusName(d) == QLatin1String(name);
}
// True when a nested event loop ran inside `call` (a modal page was shown): a 0 ms timer cannot fire otherwise.
template<typename F> bool runsEventLoop(F call) {
    bool fired = false;
    QTimer::singleShot(0, qApp, [&fired] { fired = true; });
    call();
    const bool ran = fired;
    QCoreApplication::processEvents();   // let the timer go if it did not fire
    return ran;
}

QImage render(QWidget* w) { return w->grab().toImage(); }
int countColour(const QImage& img, const QColor& c, const QRect& area = QRect()) {
    const QRect r = area.isNull() ? img.rect() : area.intersected(img.rect());
    int n = 0;
    for(int y = r.top(); y <= r.bottom(); ++y)
        for(int x = r.left(); x <= r.right(); ++x)
            if(QColor(img.pixel(x, y)) == c) ++n;
    return n;
}
QColor px(const QImage& img, int x, int y) { return QColor(img.pixel(x, y)); }
// Pixels that are text ink on a dark (near white) or light (near black) background.
int countInk(const QImage& img, const QRect& area, bool dark) {
    int n = 0;
    for(int y = area.top(); y <= area.bottom(); ++y)
        for(int x = area.left(); x <= area.right(); ++x) {
            const QColor c = QColor(img.pixel(x, y));
            if(dark ? (c.red() > 200 && c.green() > 200 && c.blue() > 200) : (c.red() < 60 && c.green() < 60 && c.blue() < 60)) ++n;
        }
    return n;
}
// Row of the current-speed line: the first row of which more than 80 % of the pixels have `lineColour`.
int lineRow(const QImage& img, const QColor& lineColour) {
    for(int y = 0; y < img.height(); ++y) {
        int n = 0;
        for(int x = 0; x < img.width(); ++x) if(px(img, x, y) == lineColour) ++n;
        if(n > img.width() * 8 / 10) return y;
    }
    return -1;
}
// Device pixels of the widget at the current DPR.
int dev(const QWidget* w, double logical) { return int(std::lround(logical * w->devicePixelRatioF())); }

ExplorerSpeedGraph* makeGraph(bool dark, ExplorerSpeedGraph::State state, double progress, const QVector<ExplorerSpeedGraph::Sample>& s) {
    auto* g = new ExplorerSpeedGraph;
    g->setDark(dark);
    g->setState(state);
    g->setProgress(progress);
    g->setSamples(s);
    g->show();
    return g;
}
QVector<ExplorerSpeedGraph::Sample> ramp(int n, double toFraction, double from, double to) {
    QVector<ExplorerSpeedGraph::Sample> v;
    for(int i = 0; i < n; ++i) {
        const double t = n > 1 ? double(i) / (n - 1) : 0;
        v.append({toFraction * double(i + 1) / n, from + (to - from) * t, 1.0});
    }
    return v;
}
QVector<ExplorerConflictDialog::ConflictItem> vmFixture() {
    // The 12 files of the VM capture: 1,2,6,8,10 identical; 3,7,12 other date; 4,9 other size; 5,11 both.
    QVector<ExplorerConflictDialog::ConflictItem> v;
    const QDateTime base(QDate(2026, 11, 20), QTime(10, 0));
    const bool dateDiff[12] = {false, false, true, false, true, false, true, false, false, false, true, true};
    const bool sizeDiff[12] = {false, false, false, true, true, false, false, false, true, false, true, false};
    for(int i = 1; i <= 12; ++i) {
        ExplorerConflictDialog::ConflictItem it;
        it.key = QStringLiteral("/dst/arq-%1.dat").arg(i, 2, 10, QLatin1Char('0'));
        it.source = {QStringLiteral("arq-%1.dat").arg(i, 2, 10, QLatin1Char('0')), QStringLiteral("srcc"), quint64(1048576 + i * 17408), base};
        it.dest = {it.source.name, QStringLiteral("dstc"), it.source.size + (sizeDiff[i - 1] ? 5000 : 0), base};
        if(dateDiff[i - 1]) it.dest.modified = base.addDays(3).addSecs(60 * i);
        v << it;
    }
    return v;
}
std::unique_ptr<ExplorerConflictListDialog> listDialog(const QVector<ExplorerConflictDialog::ConflictItem>& items) {
    auto d = std::make_unique<ExplorerConflictListDialog>(items);
    d->show();
    return d;
}

using R = ExplorerConflictDialog::Result;
struct EngineRun {
    QTemporaryDir root;
    QString src, dst;
    QStringList names{QStringLiteral("a.dat"), QStringLiteral("b.dat"), QStringLiteral("c.dat"), QStringLiteral("d.dat"), QStringLiteral("e.dat")};
    EngineRun() {
        src = root.filePath(QStringLiteral("src")); dst = root.filePath(QStringLiteral("dst"));
        QDir().mkpath(src); QDir().mkpath(dst);
        for(const QString& n : names) {
            write(src + QLatin1Char('/') + n, "SRC-" + n.toUtf8() + "-new");
            write(dst + QLatin1Char('/') + n, "DST-" + n.toUtf8());
        }
    }
    static void write(const QString& path, const QByteArray& data) { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(data); }
    QByteArray read(const QString& name) const { QFile f(dst + QLatin1Char('/') + name); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>"); }
    QByteArray srcData(const QString& n) const { return "SRC-" + n.toUtf8() + "-new"; }
    QByteArray dstData(const QString& n) const { return "DST-" + n.toUtf8(); }
    bool copy() {
        Fm::FilePathList list;
        for(const QString& n : names) list.push_back(Fm::FilePath::fromLocalPath((src + QLatin1Char('/') + n).toLocal8Bit().constData()));
        Fm::FileOperation::setDialogFactory(&createExplorerTransferDialog);
        Fm::FileOperation* op = Fm::FileOperation::copyFiles(list, Fm::FilePath::fromLocalPath(dst.toLocal8Bit().constData()));
        QSignalSpy spy(op, &Fm::FileOperation::finished);
        const bool done = spy.count() > 0 || spy.wait(20000);
        Fm::FileOperation::setDialogFactory(nullptr);
        return done;
    }
};
// Several sources that carry the SAME file name (a search result: /a/x.txt and /b/x.txt) towards one destination folder that already has
// that name. Every path is raw bytes: names need not be UTF-8. `sources` are paths relative to `root`.
struct SameNameRun {
    QTemporaryDir root;
    QByteArray dst;
    QList<QByteArray> sources;
    SameNameRun() { dst = base() + "/dst"; QDir().mkpath(QString::fromLocal8Bit(dst)); }
    QByteArray base() const { return root.path().toLocal8Bit(); }
    bool put(const QByteArray& path, const QByteArray& data) {   // absolute path; creates the folder
        const int slash = path.lastIndexOf('/');
        QDir().mkpath(QString::fromLocal8Bit(path.left(slash)));
        const int fd = ::open(path.constData(), O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0600);
        if(fd < 0) return false;
        const bool ok = ::write(fd, data.constData(), size_t(data.size())) == data.size();
        ::close(fd);
        return ok;
    }
    static QByteArray slurp(const QByteArray& path) {
        const int fd = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
        if(fd < 0) return "<missing>";
        QByteArray out;
        char buf[256];
        for(ssize_t n; (n = ::read(fd, buf, sizeof buf)) > 0;) out.append(buf, int(n));
        ::close(fd);
        return out;
    }
    bool exists(const QByteArray& path) const { struct stat st; return ::lstat(path.constData(), &st) == 0; }
    bool run(bool move) {
        Fm::FilePathList list;
        for(const QByteArray& p : sources) list.push_back(Fm::FilePath::fromLocalPath(p.constData()));
        Fm::FileOperation::setDialogFactory(&createExplorerTransferDialog);
        Fm::FileOperation* op = move ? Fm::FileOperation::moveFiles(list, Fm::FilePath::fromLocalPath(dst.constData()))
                                     : Fm::FileOperation::copyFiles(list, Fm::FilePath::fromLocalPath(dst.constData()));
        QSignalSpy spy(op, &Fm::FileOperation::finished);
        const bool done = spy.count() > 0 || spy.wait(20000);
        Fm::FileOperation::setDialogFactory(nullptr);
        return done;
    }
};
}  // namespace

class TransferDialogTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() {
        ExplorerTransferDialog::setExtraShowDelayMs(0);   // the audits / captures show the delete windows at once (the real app waits 200 ms more, w17)
        QVERIFY2(qEnvironmentVariableIsSet("EXPLORER_TRANSFER_DIALOG_CONF"), "the test must not write the real profile");
        ExplorerConflictDialog::setInputShieldMsForTesting(0);   // most tests answer a page the instant it is shown; the shield tests set it back
    }
    void init() { ExplorerTransferDialog::forgetRememberedDetails(); ExplorerConflictDialog::setInputShieldMsForTesting(0); }

    // ---- formats (measured strings) -------------------------------------------------------------------------------------------------
    void dataSizeFollowsTheShellThreeDigitsTruncated_data() {
        QTest::addColumn<qulonglong>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("2,5 GiB") << qulonglong(2684354560ULL) << QStringLiteral("2,50 GB");   // "2,50 GB" in the dialog
        QTest::newRow("100000 B truncates") << qulonglong(100000) << QStringLiteral("97,6 KB");   // "97,6 KB" (rounding would give 97,7)
        QTest::newRow("40 x 3 MiB") << qulonglong(125829120ULL) << QStringLiteral("120 MB");
        QTest::newRow("3 MiB") << qulonglong(3ULL << 20) << QStringLiteral("3,00 MB");
        QTest::newRow("zero") << qulonglong(0) << QStringLiteral("0 bytes");                    // "(0 bytes)"
        QTest::newRow("one") << qulonglong(1) << QStringLiteral("1 byte");
        QTest::newRow("1023") << qulonglong(1023) << QStringLiteral("1023 bytes");
        QTest::newRow("1 KiB") << qulonglong(1024) << QStringLiteral("1,00 KB");
        QTest::newRow("437 MB") << qulonglong(437.0 * MiB + 17) << QStringLiteral("437 MB");
        QTest::newRow("1,93 GB") << qulonglong(1.935 * GiB) << QStringLiteral("1,93 GB");
        QTest::newRow("15,5 MB") << qulonglong(15.57 * MiB) << QStringLiteral("15,5 MB");
        QTest::newRow("2 TB") << qulonglong(2.0 * GiB * 1024) << QStringLiteral("2,00 TB");
    }
    void dataSizeFollowsTheShellThreeDigitsTruncated() {
        QFETCH(qulonglong, bytes);
        QFETCH(QString, text);
        QCOMPARE(dataSize(bytes), text);
    }
    void speedUsesTheSameFigures_data() {
        QTest::addColumn<double>("bps");
        QTest::addColumn<QString>("text");
        QTest::newRow("420 MB/s") << 420.0 * MiB << QStringLiteral("420 MB/s");
        QTest::newRow("76,9 KB/s") << 76.95 * KiB << QStringLiteral("76,9 KB/s");
        QTest::newRow("1,05 GB/s") << 1.0501 * GiB << QStringLiteral("1,05 GB/s");
        QTest::newRow("11,4 MB/s") << 11.45 * MiB << QStringLiteral("11,4 MB/s");
        QTest::newRow("1,73 MB/s") << 1.735 * MiB << QStringLiteral("1,73 MB/s");
        QTest::newRow("117 KB/s") << 117.9 * KiB << QStringLiteral("117 KB/s");
        QTest::newRow("0") << 0.0 << QStringLiteral("0 bytes/s");
        QTest::newRow("negative") << -5.0 << QStringLiteral("0 bytes/s");
    }
    void speedUsesTheSameFigures() {
        QFETCH(double, bps);
        QFETCH(QString, text);
        QCOMPARE(speed(bps), text);
        QCOMPARE(ExplorerTransferFormat::speedLabel(bps), QStringLiteral("Velocidade: ") + text);
    }
    void remainingTimeWording_data() {
        QTest::addColumn<unsigned>("seconds");
        QTest::addColumn<QString>("text");
        QTest::newRow("none") << 0u << QString();
        // Observed on the VM (docs/fidelity/transfer-dialog.md section 2): 5 s steps to 30 s, 45 and "60 segundos", 15 s steps to 3 min,
        // 30 s steps beyond, whole minutes, hours + 5 minutes.
        QTest::newRow("1 s is shown as 5") << 1u << QStringLiteral("5 segundos");     // the dialog sat at "5 segundos" until the end
        QTest::newRow("5") << 5u << QStringLiteral("5 segundos");
        QTest::newRow("12 up to 15") << 12u << QStringLiteral("15 segundos");
        QTest::newRow("20") << 20u << QStringLiteral("20 segundos");
        QTest::newRow("25 observed") << 25u << QStringLiteral("25 segundos");
        QTest::newRow("30 observed") << 30u << QStringLiteral("30 segundos");
        QTest::newRow("31 -> 45 observed grid") << 31u << QStringLiteral("45 segundos");
        QTest::newRow("45 observed") << 45u << QStringLiteral("45 segundos");
        QTest::newRow("59 is 60 segundos") << 59u << QStringLiteral("60 segundos");  // never \"1 minuto\" in the dialog
        QTest::newRow("60 observed") << 60u << QStringLiteral("60 segundos");
        QTest::newRow("75 observed") << 75u << QStringLiteral("1 minuto e 15 segundos");
        QTest::newRow("90 observed") << 90u << QStringLiteral("1 minuto e 30 segundos");
        QTest::newRow("105 observed") << 105u << QStringLiteral("1 minuto e 45 segundos");
        QTest::newRow("119 up to 2 min") << 119u << QStringLiteral("2 minutos");
        QTest::newRow("135 observed") << 135u << QStringLiteral("2 minutos e 15 segundos");
        QTest::newRow("150 observed") << 150u << QStringLiteral("2 minutos e 30 segundos");
        QTest::newRow("165 observed") << 165u << QStringLiteral("2 minutos e 45 segundos");
        QTest::newRow("180 observed") << 180u << QStringLiteral("3 minutos");
        QTest::newRow("181 -> 30 s step") << 181u << QStringLiteral("3 minutos e 30 segundos");
        QTest::newRow("210 observed") << 210u << QStringLiteral("3 minutos e 30 segundos");
        QTest::newRow("330 observed") << 330u << QStringLiteral("5 minutos e 30 segundos");
        QTest::newRow("6 min") << 360u << QStringLiteral("6 minutos");
        QTest::newRow("390 observed") << 390u << QStringLiteral("6 minutos e 30 segundos");
        QTest::newRow("6 min 5 s rounds up") << 365u << QStringLiteral("6 minutos e 30 segundos");
        QTest::newRow("11 min") << 660u << QStringLiteral("11 minutos");
        QTest::newRow("14 min observed") << 840u << QStringLiteral("14 minutos");
        QTest::newRow("14 min 1 s rounds up") << 841u << QStringLiteral("15 minutos");
        QTest::newRow("30 min observed") << 1800u << QStringLiteral("30 minutos");
        QTest::newRow("59 min") << 3540u << QStringLiteral("59 minutos");
        QTest::newRow("1 h (hour wording not observed)") << 3600u << QStringLiteral("1 hora");
        QTest::newRow("1 h 15") << 4500u << QStringLiteral("1 hora e 15 minutos");
        QTest::newRow("2 h") << 7200u << QStringLiteral("2 horas");
        QTest::newRow("2 h 25 observed") << 8700u << QStringLiteral("2 horas e 25 minutos");
        QTest::newRow("2 h 21 rounds up to 2 h 25") << 8460u << QStringLiteral("2 horas e 25 minutos");
        // the grid rounds UP in 64 bits: near 2^32 a 32-bit "+ step - 1" would wrap into a few seconds (w5 correction L-7 kept in wave 7)
        QTest::newRow("largest 32-bit estimate") << 0xFFFFFFFFu << QStringLiteral("1193046 horas e 30 minutos");
        QTest::newRow("2^32 - 100 s") << 4294967196u << QStringLiteral("1193046 horas e 30 minutos");
        QTest::newRow("2^32 - 5000 s") << 4294962296u << QStringLiteral("1193045 horas e 5 minutos");
    }
    void remainingTimeWording() {
        QFETCH(unsigned, seconds);
        QFETCH(QString, text);
        QCOMPARE(remaining(seconds), text);
        if(seconds) QCOMPARE(remainingLine(seconds), QStringLiteral("Tempo restante: Cerca de ") + text);
        else QCOMPARE(remainingLine(seconds), QStringLiteral("Tempo restante: Calculando…"));
    }
    void countsUseThousandsDotAndPlural() {
        QCOMPARE(count(4021), QStringLiteral("4.021"));
        QCOMPARE(count(999), QStringLiteral("999"));
        QCOMPARE(count(78268), QStringLiteral("78.268"));
        QCOMPARE(count(1234567), QStringLiteral("1.234.567"));
        QCOMPARE(items(1), QStringLiteral("1 item"));
        QCOMPARE(items(4021), QStringLiteral("4.021 itens"));
        QCOMPARE(items(0), QStringLiteral("0 itens"));
    }

    // ---- palettes (RGB read from the captures) --------------------------------------------------------------------------------------
    void graphPalettesAreTheMeasuredOnes() {
        using G = ExplorerSpeedGraph;
        const auto d = G::colors(true, G::State::Running);
        QCOMPARE(d.background, QColor(44, 44, 44));  QCOMPARE(d.border, QColor(87, 87, 87));  QCOMPARE(d.ring, QColor(56, 56, 56));
        QCOMPARE(d.fill, QColor(96, 205, 255));      QCOMPARE(d.tint, QColor(60, 92, 107));
        QCOMPARE(d.gridIn, QColor(63, 100, 118));    QCOMPARE(d.gridOut, QColor(48, 56, 60));
        QCOMPARE(d.line, QColor(255, 255, 255));
        const auto dp = G::colors(true, G::State::Paused);
        QCOMPARE(dp.fill, QColor(252, 225, 0));      QCOMPARE(dp.tint, QColor(75, 71, 37));
        QCOMPARE(dp.gridIn, QColor(89, 83, 34));     QCOMPARE(dp.gridOut, QColor(60, 58, 40));
        const auto l = G::colors(false, G::State::Running);
        QCOMPARE(l.background, QColor(255, 255, 255)); QCOMPARE(l.border, QColor(188, 188, 188)); QCOMPARE(l.ring, QColor(230, 230, 230));
        QCOMPARE(l.fill, QColor(6, 176, 37));        QCOMPARE(l.tint, QColor(166, 229, 144));
        QCOMPARE(l.gridIn, QColor(142, 221, 123));   QCOMPARE(l.gridOut, QColor(205, 239, 211));
        QCOMPARE(l.line, QColor(0, 0, 0));
        const auto lp = G::colors(false, G::State::Paused);
        QCOMPARE(lp.fill, QColor(176, 152, 0));      QCOMPARE(lp.tint, QColor(241, 233, 151));
        QCOMPARE(lp.gridIn, QColor(235, 225, 131));  QCOMPARE(lp.gridOut, QColor(239, 234, 204));
        // Cancelling keeps the running colours (observed: the graph stayed blue).
        QCOMPARE(G::colors(true, G::State::Cancelling).fill, d.fill);
    }
    void dialogPalettesMatchTheCaptures() {
        const auto d = ExplorerDialogTheme::of(true), l = ExplorerDialogTheme::of(false);
        QCOMPARE(d.body, QColor(44, 44, 44));   QCOMPARE(d.separator, QColor(77, 77, 77));   QCOMPARE(d.barFill, QColor(96, 205, 255));
        QCOMPARE(d.barPaused, QColor(252, 225, 0)); QCOMPARE(d.barTrack, QColor(56, 56, 56)); QCOMPARE(d.barBorder, QColor(87, 87, 87));
        QCOMPARE(l.body, QColor(255, 255, 255)); QCOMPARE(l.separator, QColor(227, 227, 227)); QCOMPARE(l.barFill, QColor(15, 123, 15));
        QCOMPARE(l.barTrack, QColor(230, 230, 230)); QCOMPARE(l.barBorder, QColor(188, 188, 188));
    }

    // ---- graph geometry and colours, in device pixels (+-1 px; run at DPR 1 / 1.5 / 2) ----------------------------------------------
    void graphGeometryAndColoursDark() { graphGeometry(true); }
    void graphGeometryAndColoursLight() { graphGeometry(false); }

    void graphBordersRingAndSizeAtEveryDpr() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.5, ramp(6, 0.5, 100 * MiB, 200 * MiB)));
        const double dpr = g->devicePixelRatioF();
        QCOMPARE(g->size(), QSize(395, 80));
        const QImage img = render(g.get());
        const int t = std::max(1, int(std::floor(dpr)));
        QCOMPARE(img.width(), int(std::lround(395 * dpr)));
        QCOMPARE(img.height(), int(std::lround(80 * dpr)));
        for(const int x : {0, img.width() - 1}) QCOMPARE(px(img, x, img.height() / 2), QColor(87, 87, 87));
        for(const int y : {0, img.height() - 1}) QCOMPARE(px(img, img.width() / 2, y), QColor(87, 87, 87));
        QCOMPARE(px(img, t, img.height() / 2), QColor(56, 56, 56));                  // ring just inside the border, over the tint
        QCOMPARE(px(img, img.width() - 1 - t, img.height() / 2), QColor(56, 56, 56));
        QCOMPARE(px(img, img.width() / 2, t), QColor(56, 56, 56));
        QCOMPARE(px(img, img.width() / 2, img.height() - 1 - t), QColor(56, 56, 56));
    }

    void noDataDrawsOnlyBackgroundAndGrid() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.0, {}));
        const QImage img = render(g.get());
        QCOMPARE(countColour(img, QColor(96, 205, 255)), 0);
        QCOMPARE(countColour(img, QColor(60, 92, 107)), 0);       // no tint without a sample
        QCOMPARE(countColour(img, QColor(255, 255, 255)), 0);     // no line, no label
        QVERIFY(g->speedText().isEmpty());
        QVERIFY(countColour(img, QColor(48, 56, 60)) > 100);      // grid beyond the (zero) progress
    }

    void speedLineAndLabelFollowTheCurrentSpeedAndHideWhenPaused() {
        auto s = ramp(8, 0.6, 50 * MiB, 212 * MiB);
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.6, s));
        QCOMPARE(g->speedText(), QStringLiteral("Velocidade: 212 MB/s"));
        const QImage run = render(g.get());
        const int t = std::max(1, int(std::floor(g->devicePixelRatioF())));
        // the line is one device-pixel row of pure white, plot-wide
        int lineRows = 0;
        for(int y = 0; y < run.height(); ++y) {
            int white = 0;
            for(int x = 0; x < run.width(); ++x) if(px(run, x, y) == QColor(255, 255, 255)) ++white;
            if(white > run.width() * 8 / 10) ++lineRows;
        }
        QCOMPARE(lineRows, t);
        g->setState(ExplorerSpeedGraph::State::Paused);
        QVERIFY(g->speedText().isEmpty());                         // paused: no label ...
        QCOMPARE(countColour(render(g.get()), QColor(255, 255, 255)), 0);   // ... and no line
        g->setState(ExplorerSpeedGraph::State::Cancelling);
        QCOMPARE(g->speedText(), QStringLiteral("Velocidade: 212 MB/s"));   // cancelling keeps them (observed)
        g->setCurrentSpeed(125 * MiB);
        QCOMPARE(g->speedText(), QStringLiteral("Velocidade: 125 MB/s"));
    }

    void labelSitsAboveTheLineRightAlignedAndFlipsBelowAtTheTop() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.6, ramp(8, 0.6, 50 * MiB, 100 * MiB)));
        g->setCurrentSpeed(50 * MiB);
        const QImage img = render(g.get());
        const double dpr = g->devicePixelRatioF();
        // find the line row, then look for label ink (white) in the 14 device rows above it, right part only
        int lineY = -1;
        for(int y = 0; y < img.height() && lineY < 0; ++y) {
            int white = 0;
            for(int x = 0; x < img.width(); ++x) if(px(img, x, y) == QColor(255, 255, 255)) ++white;
            if(white > img.width() * 8 / 10) lineY = y;
        }
        QVERIFY(lineY > 0);
        const QRect above(img.width() / 2, std::max(0, lineY - int(16 * dpr)), img.width() / 2 - int(2 * dpr), int(15 * dpr));
        const QRect below(img.width() / 2, lineY + std::max(1, int(std::floor(dpr))), img.width() / 2 - int(2 * dpr), int(15 * dpr));
        QVERIFY(countInk(img, above, true) > 8);
        QCOMPARE(countInk(img, below, true), 0);
    }

    void curveStartsAtTheLeftEdgeAtTheFirstSampleValue() {
        // Measured: the curve touches the left edge of the plot at the height of the first sample (no ramp from the corner).
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.5, ramp(6, 0.5, 100 * MiB, 100 * MiB)));
        const QImage img = render(g.get());
        const int t = std::max(1, int(std::floor(g->devicePixelRatioF())));
        const int x = 2 * t;                                       // first plot column
        int top = -1;
        for(int y = 2 * t; y < img.height() - 2 * t && top < 0; ++y) if(px(img, x, y) == QColor(96, 205, 255)) top = y;
        QVERIFY(top > 2 * t);
        // flat series: first column and a column at 40 % of the progress have the same top
        const int mid = int(img.width() * 0.2);
        int topMid = -1;
        for(int y = 2 * t; y < img.height() - 2 * t && topMid < 0; ++y) if(px(img, mid, y) == QColor(96, 205, 255)) topMid = y;
        QVERIFY2(qAbs(top - topMid) <= 1, qPrintable(QStringLiteral("%1 vs %2").arg(top).arg(topMid)));
    }

    void scaleStartsWithThePeakAtHalfAndRescalesAboveSeventyPercent() {
        ExplorerSpeedGraph g;
        g.appendSample({0.05, 100 * MiB, 1});
        QVERIFY(qAbs(g.peakFraction() - 0.5) < 1e-9);               // measured: the first curve peaks at ~half the height
        g.appendSample({0.10, 130 * MiB, 1});                       // 0.65: no rescale yet (the tallest frames sat at 60..71 %)
        QVERIFY(qAbs(g.peakFraction() - 0.65) < 1e-9);
        const double before = g.axisMax();
        g.appendSample({0.15, 143 * MiB, 1});                       // 0.715 > 0.70: the whole curve is redrawn smaller
        QVERIFY(qAbs(g.peakFraction() - 0.5) < 1e-9);               // the new axis maximum is twice the peak
        // Two Windows frames showed every height scaled by 0.69..0.71 when the peak crossed ~70 %
        const double factor = before / g.axisMax();
        QVERIFY2(factor >= 0.69 && factor <= 0.71, qPrintable(QString::number(factor)));
    }

    void aLargePeakJumpRescalesToTwicePeakInOneStepNotMeasuredOnWindows() {
        // Windows frames only showed a 0.69..0.71 rescale (peak 52 -> 36 of 76 px). A jump far beyond that is NOT measured: the app
        // applies the same rule (axis = 2 x peak), so the new peak sits at half the plot height whatever the factor was.
        auto* g = new ExplorerSpeedGraph;
        std::unique_ptr<ExplorerSpeedGraph> keep(g);
        g->setSamples({{0.1, 10 * MiB, 1.0}, {0.2, 12 * MiB, 1.0}});
        const double before = g->peakFraction();
        QVERIFY(qAbs(before - 0.6) < 0.1);                                   // 12 vs axis 20: still the first scale
        g->appendSample({0.3, 400 * MiB, 1.0});                              // 33x jump
        QVERIFY2(qAbs(g->peakFraction() - 0.5) < 1e-9, "the new peak is drawn at half the height");
        g->appendSample({0.4, 8 * MiB, 1.0});                                // falling back never shrinks the axis (incremental path)
        QVERIFY(qAbs(g->peakFraction() - 0.5) < 1e-9);
    }

    void ringBufferKeepsTheWholeTransferInsideItsCapacity() {
        ExplorerSpeedGraph g;
        double bytes = 0;
        constexpr int n = 5000;
        for(int i = 1; i <= n; ++i) {
            QVERIFY(g.appendSample({double(i) / n, 10000.0, 1.0}));
            bytes += 10000.0;
        }
        const auto s = g.samples();
        QVERIFY2(s.size() <= g.capacity(), qPrintable(QString::number(s.size())));
        QVERIFY(s.size() > 256);
        double sum = 0;
        for(int i = 0; i < s.size(); ++i) {
            if(i) QVERIFY(s[i].fraction >= s[i - 1].fraction);
            QVERIFY(qAbs(s[i].bytesPerSecond - 10000.0) < 1e-6);
            sum += s[i].bytesPerSecond * s[i].intervalSeconds;
        }
        QVERIFY(qAbs(sum - bytes) < 1.0);                            // merging conserves bytes and time
        QCOMPARE(s.last().fraction, 1.0);
        QVERIFY(!g.appendSample({0.5, 1.0, 1.0}));                   // x never goes backwards
    }

    void graphIsAccessibleWithNameAndCurrentSpeed() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.6, ramp(8, 0.6, 50 * MiB, 212 * MiB)));
        QAccessibleInterface* a = QAccessible::queryAccessibleInterface(g.get());
        QVERIFY(a);
        QCOMPARE(a->role(), QAccessible::Graphic);
        QVERIFY(!a->text(QAccessible::Name).isEmpty());
        QCOMPARE(a->text(QAccessible::Value), QStringLiteral("Velocidade: 212 MB/s"));
        g->setState(ExplorerSpeedGraph::State::Paused);
        QCOMPARE(a->text(QAccessible::Value), QStringLiteral("Pausado"));
    }

    // ---- dialog: modes, themes, texts -----------------------------------------------------------------------------------------------
    void modesHaveTheMeasuredSizeInBothThemes() {
        for(const bool dark : {true, false}) {
            DialogFixture fx;
            QVERIFY(fx.dialog);
            fx.dialog->setDarkTheme(dark);
            fx.dialog->show();
            QCOMPARE(fx.dialog->size(), QSize(449, 165));           // offscreen: no shadow margin
            auto* more = fx.child<QPushButton>("transferDetailsButton");
            QTest::mouseClick(more, Qt::LeftButton);
            QCOMPARE(fx.dialog->size(), QSize(449, 287));
            QCOMPARE(fx.child<ExplorerSpeedGraph>("transferSpeedGraph")->geometry(), QRect(27, 90, 395, 80));
            QCOMPARE(fx.child<QLabel>("transferDetailName")->geometry().y(), 181);
            QTest::mouseClick(more, Qt::LeftButton);
            QCOMPARE(fx.dialog->size(), QSize(449, 165));
        }
    }

    void windowIsAFramelessIndependentTopLevelWithRoundedCorners() {
        DialogFixture fx;
        fx.dialog->show();
        QVERIFY(fx.dialog->windowFlags() & Qt::FramelessWindowHint);
        QVERIFY(fx.dialog->isWindow());
        QVERIFY(!fx.dialog->parentWidget());
        QVERIFY(fx.dialog->testAttribute(Qt::WA_TranslucentBackground));   // offscreen always composes
        const QImage img = render(fx.dialog.get());
        QCOMPARE(QColor::fromRgba(img.pixel(0, 0)).alpha(), 0);            // the four corners are transparent ...
        QCOMPARE(QColor::fromRgba(img.pixel(img.width() - 1, 0)).alpha(), 0);
        QCOMPARE(QColor::fromRgba(img.pixel(0, img.height() - 1)).alpha(), 0);
        QCOMPARE(QColor::fromRgba(img.pixel(img.width() - 1, img.height() - 1)).alpha(), 0);
        QCOMPARE(QColor::fromRgba(img.pixel(224, 0)).alpha(), 255);        // ... the straight edges are not
        // radius 8: the arc runs from (0,8) to (8,0): the diagonal pixel (1,1) is outside, (6,6) is inside
        QCOMPARE(QColor::fromRgba(img.pixel(1, 1)).alpha(), 0);
        QVERIFY(QColor::fromRgba(img.pixel(6, 6)).alpha() > 200);
    }

    void bodyTitleBarAndSeparatorColoursPerTheme() {
        for(const bool dark : {true, false}) {
            DialogFixture fx;
            fx.dialog->setDarkTheme(dark);
            fx.dialog->show();
            const auto t = ExplorerDialogTheme::of(dark);
            const QImage img = render(fx.dialog.get());
            QCOMPARE(px(img, 10, 60), t.body);                              // below the title strip
            QCOMPARE(px(img, 200, 5), t.titleBar);                          // title strip (30 px + border)
            QCOMPARE(px(img, 224, 120), t.separator);                       // collapsed footer separator row
            QCOMPARE(px(img, 224, 0), t.border);                            // 1 px border (top edge)
            QCOMPARE(px(img, 0, 100), t.border);
        }
    }

    void barColoursPerThemeAndState() {
        for(const bool dark : {true, false}) {
            DialogFixture fx;
            fx.dialog->setPauseAvailable(true);
            fx.dialog->setDarkTheme(dark);
            fx.dialog->show();
            fx.dialog->setPercent(60);
            const auto t = ExplorerDialogTheme::of(dark);
            auto* bar = fx.child<QProgressBar>("transferProgress");
            const auto at = [&](int x256) { const QImage i = bar->grab().toImage(); return QColor(i.pixel(i.width() * x256 / 256, i.height() / 2)); };
            QCOMPARE(at(64), t.barFill);
            QCOMPARE(at(250), t.barTrack);                                  // beyond 60 %
            fx.dialog->applyTransferState(ExplorerTransferController::State::Paused, true);
            QCOMPARE(at(64), t.barPaused);
            QCOMPARE(bar->geometry(), QRect(27, 90, 395, 15));
            const QImage edge = bar->grab().toImage();
            QCOMPARE(QColor(edge.pixel(0, 7)), t.barBorder);
        }
    }

    void detailsPreferenceIsRememberedBetweenWindowsAndRuns() {
        QVERIFY(!ExplorerTransferDialog::rememberedDetailsExpanded());
        {
            DialogFixture fx;
            QVERIFY(!fx.dialog->detailsExpanded());                         // default: Mais detalhes (collapsed)
            QTest::mouseClick(fx.child<QPushButton>("transferDetailsButton"), Qt::LeftButton);
            QVERIFY(fx.dialog->detailsExpanded());
        }
        QVERIFY(ExplorerTransferDialog::rememberedDetailsExpanded());
        {
            DialogFixture next;                                              // a later operation opens expanded
            QVERIFY(next.dialog->detailsExpanded());
            QCOMPARE(next.dialog->size(), QSize(449, 287));
            QCOMPARE(next.child<QPushButton>("transferDetailsButton")->text(), QStringLiteral("Menos detalhes"));
            QTest::mouseClick(next.child<QPushButton>("transferDetailsButton"), Qt::LeftButton);
        }
        QVERIFY(!ExplorerTransferDialog::rememberedDetailsExpanded());
        QVERIFY(!DialogFixture().dialog->detailsExpanded());
    }

    void severalWindowsCascadeInsteadOfStackingExactly() {
        DialogFixture a, b, c;
        a.dialog->show(); b.dialog->show(); c.dialog->show();
        QCOMPARE(b.dialog->pos(), a.dialog->pos() + QPoint(32, 32));
        QCOMPARE(c.dialog->pos(), a.dialog->pos() + QPoint(64, 64));
        QVERIFY(a.dialog->isVisible() && b.dialog->isVisible() && c.dialog->isVisible());   // independent windows, all alive
    }

    void textsFollowTheObservedWording() {
        DialogFixture fx;
        fx.dialog->show();
        auto* summary = fx.child<QLabel>("transferSummary");
        QCOMPARE(QTextDocumentFragment_plain(summary->text()), QStringLiteral("Copiando 1 item de src para dst1"));
        fx.dialog->setFilesProcessed(0, 4021);
        QCOMPARE(QTextDocumentFragment_plain(summary->text()), QStringLiteral("Copiando 4.021 itens de src para dst1"));
        fx.dialog->setDetailsExpanded(true, false);
        constexpr std::uint64_t total = 3ULL << 30;
        fx.dialog->setDataTransferred(1ULL << 30, total);
        fx.dialog->setFilesProcessed(21, 4021);
        QCOMPARE(fx.child<QLabel>("transferDetailItems")->text(), QStringLiteral("Itens restantes: 4.000 (2,00 GB)"));
        fx.dialog->setRemainingTime(75);
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 1 minuto e 15 segundos"));
        fx.dialog->setRemainingTime(0);   // libfm's "less than a second left" after an estimate: measured Windows stays at 5 s, not "Calculando"
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 5 segundos"));
    }

    void discoveringItemsUntilTheOperationIsPrepared() {
        // a fresh dialog (before libfm announces the items) says so
        QTemporaryDir d;
        QFile f(d.filePath(QStringLiteral("x"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        Fm::FilePathList list{Fm::FilePath::fromLocalPath(d.filePath(QStringLiteral("x")).toLocal8Bit().constData())};
        Fm::FileOperation op(Fm::FileOperation::Copy, list);
        std::unique_ptr<ExplorerTransferDialog> raw(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
        QVERIFY(raw->discovering());
        QCOMPARE(raw->findChild<QLabel*>(QStringLiteral("transferSummary"))->text(), QStringLiteral("Descobrindo itens"));
        raw->setPrepared();
        QVERIFY(!raw->discovering());
    }

    void titleSaysPausandoBeforeTheAckAndCancelandoEmptiesTheEta() {
        DialogFixture fx;
        fx.dialog->setPauseAvailable(true);
        fx.dialog->setPercent(41);
        fx.dialog->setRemainingTime(5);
        using S = ExplorerTransferController::State;
        fx.dialog->applyTransferState(S::Pausing, false);
        QCOMPARE(fx.dialog->windowTitle(), QStringLiteral("Pausando - 41% concluído"));    // observed in the light-theme frames
        QCOMPARE(fx.child<QLabel>("transferPercent")->text(), QStringLiteral("Pausando - 41% concluído"));
        fx.dialog->applyTransferState(S::Paused, true);
        QCOMPARE(fx.dialog->windowTitle(), QStringLiteral("Pausado - 41% concluído"));
        fx.dialog->applyTransferState(S::Running, false);
        fx.dialog->applyTransferState(S::Cancelling, false);
        QCOMPARE(fx.dialog->windowTitle(), QStringLiteral("Cancelando - 41% concluído"));
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante:"));   // observed: empty
        QCOMPARE(fx.dialog->speedGraph()->state(), ExplorerSpeedGraph::State::Cancelling);   // graph stays blue (observed)
    }

    void graphFollowsTheLiveFeedOncePerSecond() {
        DialogFixture fx;
        qint64 now = 0;
        fx.dialog->setClockForTesting([&now] { return now; });
        constexpr std::uint64_t total = 100'000'000;
        fx.dialog->setDataTransferred(0, total);                          // baseline
        now = 400; fx.dialog->setDataTransferred(4'000'000, total);       // well under a second: ignored
        now = 700; fx.dialog->setDataTransferred(7'000'000, total);
        QCOMPARE(fx.dialog->speedSamples().size(), 0);
        now = 1000; fx.dialog->setDataTransferred(10'000'000, total);     // the second sample point
        QCOMPARE(fx.dialog->speedSamples().size(), 1);
        QCOMPARE(fx.dialog->speedSamples().first().bytesPerSecond, 10'000'000.0);
        now = 1500; fx.dialog->setDataTransferred(12'000'000, total);
        QCOMPARE(fx.dialog->speedSamples().size(), 1);
        now = 2000; fx.dialog->setDataTransferred(20'000'000, total);
        QCOMPARE(fx.dialog->speedSamples().size(), 2);
        QCOMPARE(fx.dialog->speedGraph()->samples().size(), 2);           // the graph model got them
    }

    void liveFeedJitterDoesNotDropSamples() {
        // libfm calls setDataTransferred every second tick of a 500 ms QTimer: the intervals scatter around 1000 ms (975..1025 seen).
        DialogFixture fx;
        qint64 now = 0;
        fx.dialog->setClockForTesting([&now] { return now; });
        constexpr std::uint64_t total = 1'000'000'000;
        fx.dialog->setDataTransferred(0, total);
        std::uint64_t bytes = 0;
        int expected = 0;
        for(const int step : {975, 1025, 990, 1010, 980, 1020, 999, 1001}) {
            now += step; bytes += std::uint64_t(step) * 10'000;     // 10 MB/s
            fx.dialog->setDataTransferred(bytes, total);
            QCOMPARE(fx.dialog->speedSamples().size(), ++expected);
        }
        for(const ExplorerTransferDialog::SpeedSample& sample : fx.dialog->speedSamples()) QVERIFY(qAbs(sample.bytesPerSecond - 10'000'000.0) < 1.0);
    }

    void estimateOfZeroAfterTheFirstOneMeansAlmostDone() {
        DialogFixture fx;
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Calculando…"));
        fx.dialog->setRemainingTime(0);                                  // no estimate yet: still calculating
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Calculando…"));
        fx.dialog->setRemainingTime(40);                                 // the measured grid has no 40: 30 is followed by 45 (wave 6, docs section 2)
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 45 segundos"));
        fx.dialog->setRemainingTime(0);                                  // under a second left: the measured row stays at 5 s
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 5 segundos"));
        fx.dialog->setRemainingTime(0xFFFFFFFFu);                        // the largest 32-bit estimate must not wrap into a small one
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 1193046 horas e 30 minutos"));   // hours are rounded UP to the 5-minute grid, in 64 bits
    }

    void refreshingTenTimesASecondDoesNotFloodTheScreenReader() {
        DialogFixture fx;
        fx.dialog->setPauseAvailable(true);
        qint64 now = 0;
        fx.dialog->setClockForTesting([&now] { return now; });
        fx.dialog->setDataTransferred(0, 1000);
        now = 1000; fx.dialog->setDataTransferred(300, 1000);
        fx.dialog->setPercent(30);
        ExplorerSpeedGraph* graph = fx.dialog->speedGraph();
        const int before = graph->accessibilityAnnouncements();
        struct StyleCounter final : QObject {
            int n = 0;
            bool eventFilter(QObject*, QEvent* e) override { if(e->type() == QEvent::StyleChange) ++n; return false; }
        } counter;
        fx.child<QProgressBar>("transferProgress")->installEventFilter(&counter);
        const int& styleChanges = counter.n;
        for(int i = 0; i < 20; ++i) fx.dialog->applyTransferState(ExplorerTransferController::State::Running, false);   // the controller's 100 ms tick
        QCOMPARE(graph->accessibilityAnnouncements(), before);                   // same value: not announced again
        QCOMPARE(styleChanges, 0);                                               // the bar is not re-polished 10 times a second either
        graph->setCurrentSpeed(1234.0 * MiB);                                    // positive control: a real change IS announced
        QCOMPARE(graph->accessibilityAnnouncements(), before + 1);
        QCOMPARE(fx.dialog->speedGraph()->samples().size(), 1);
    }

    // ---- conflict and error pages ---------------------------------------------------------------------------------------------------
    void singleConflictHasTheThreeMeasuredChoices() {
        ExplorerConflictDialog::FileFacts s{QStringLiteral("grande-2g5.bin"), QStringLiteral("src"), 2684354560ULL, QDateTime::currentDateTime()};
        ExplorerConflictDialog::FileFacts d{QStringLiteral("grande-2g5.bin"), QStringLiteral("dst1"), 2684354560ULL, QDateTime::currentDateTime()};
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(
            QStringLiteral("Copiando 1 item de <a href=\"#\">src</a> para <a href=\"#\">dst1</a>"), s, d));
        dlg->show();
        QCOMPARE(dlg->windowTitle(), QStringLiteral("Substituir ou Ignorar Arquivos"));
        QCOMPARE(dlg->headline(), QStringLiteral("O destino já tem um arquivo chamado \"grande-2g5.bin\""));
        QCOMPARE(dlg->optionCount(), 3);
        QCOMPARE(dlg->optionButton(0)->text(), QStringLiteral("Substituir o arquivo no destino"));
        QCOMPARE(dlg->optionButton(1)->text(), QStringLiteral("Ignorar este arquivo"));
        QCOMPARE(dlg->optionButton(2)->text(), QStringLiteral("Comparar informações para ambos os arquivos"));
        QCOMPARE(dlg->size(), QSize(449, 286));
        // measured rows: x 27..421, y 103 / 144 / 185, 40 px tall
        for(int i = 0; i < 3; ++i) QCOMPARE(dlg->optionButton(i)->geometry(), QRect(27, 103 + 41 * i, 395, 40));
        // The page opens by itself: it must not open on the destructive row (Windows does; here a stray Enter only skips).
        QCOMPARE(dlg->focusedOption(), 1);
        press(dlg.get(), Qt::Key_Up);                 // an explicit move to the first row...
        QCOMPARE(dlg->focusedOption(), 0);
        press(dlg.get(), Qt::Key_Return);             // ...and an explicit Enter on it
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Replace);
    }

    void multipleConflictsAnnounceTheCount() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("Copiando 40 itens"), 40));
        QCOMPARE(dlg->headline(), QStringLiteral("O destino tem 40 arquivos com os mesmos nomes"));
        QCOMPARE(dlg->optionButton(0)->text(), QStringLiteral("Substituir os arquivos no destino"));
        QCOMPARE(dlg->optionButton(1)->text(), QStringLiteral("Ignorar estes arquivos"));
        QCOMPARE(dlg->optionButton(2)->text(), QStringLiteral("Deixe-me decidir para cada arquivo"));
        dlg->show();
        QTest::mouseClick(dlg->optionButton(0), Qt::LeftButton);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Replace);
    }

    void escapeCancelsAndComparisonMapsTheTwoCheckboxes() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("x"), 2));
        dlg->show();
        QTest::keyClick(dlg.get(), Qt::Key_Escape);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Cancel);
        std::unique_ptr<ExplorerConflictDialog> one(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        using R = ExplorerConflictDialog::Result;
        one->setCompareChoiceForTesting(true, true);  QCOMPARE(one->compare(), R::KeepBoth);
        one->setCompareChoiceForTesting(true, false); QCOMPARE(one->compare(), R::Replace);
        one->setCompareChoiceForTesting(false, true); QCOMPARE(one->compare(), R::Skip);
        one->setCompareChoiceForTesting(false, false); QCOMPARE(one->compare(), R::Cancel);   // (seam only: the real page keeps both = Skip, see below)
        QCOMPARE(ExplorerConflictDialog::numberedName(QStringLiteral("grande-2g5.bin"), 2), QStringLiteral("grande-2g5 (2).bin"));
        QCOMPARE(ExplorerConflictDialog::numberedName(QStringLiteral("LEIAME"), 3), QStringLiteral("LEIAME (3)"));
    }

    void errorPageOffersRetryAndCancel() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::error(
            QStringLiteral("Arquivo em Uso"), QStringLiteral("A ação não pode ser concluída.\nFeche o arquivo e tente novamente."), {}));
        dlg->show();
        QCOMPARE(dlg->windowTitle(), QStringLiteral("Arquivo em Uso"));
        QCOMPARE(dlg->size(), QSize(449, 268));
        QVERIFY(dlg->retryButton() && dlg->cancelButton());
        QCOMPARE(dlg->retryButton()->text(), QStringLiteral("Tentar novamente"));
        QCOMPARE(dlg->cancelButton()->text(), QStringLiteral("Cancelar"));
        // measured 104 x 23 with the right edge at 318; the button grows to the caption + 7 px per side when the font is wider (text-fit contract)
        QVERIFY(dlg->retryButton()->width() >= 104);
        QCOMPARE(dlg->retryButton()->geometry().right() + 1, 318);
        QCOMPARE(dlg->retryButton()->geometry().y(), 184);
        QCOMPARE(dlg->retryButton()->height(), 23);
        QCOMPARE(dlg->cancelButton()->geometry(), QRect(330, 184, 92, 23));
        QTest::mouseClick(dlg->retryButton(), Qt::LeftButton);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Retry);
    }

    // ---- keyboard on the conflict page: focus == highlight == what Enter/Space send to the engine -----------------------------------------
    void keyboardNeverReplacesWithoutAnExplicitChoice_data() {
        QTest::addColumn<bool>("multiple");
        QTest::addColumn<QString>("keys");
        for(const bool multiple : {false, true})
            for(const char* keys : {"", "Tab", "Tab,Tab", "Tab,Tab,Tab", "Tab,Tab,Tab,Tab", "Backtab", "Backtab,Backtab", "Backtab,Backtab,Backtab",
                                    "Down", "Down,Down", "Down,Down,Down", "Up", "Up,Up", "Up,Up,Up", "Tab,Backtab", "Down,Up,Tab", "Tab,Tab,Backtab"})
                QTest::newRow(qPrintable(QStringLiteral("%1 [%2]").arg(multiple ? QStringLiteral("vários") : QStringLiteral("um"), QString::fromLatin1(keys))))
                    << multiple << QString::fromLatin1(keys);
    }
    void keyboardNeverReplacesWithoutAnExplicitChoice() {
        QFETCH(bool, multiple);
        QFETCH(QString, keys);
        using R = ExplorerConflictDialog::Result;
        std::unique_ptr<ExplorerConflictDialog> dlg(multiple ? ExplorerConflictDialog::multiple(QStringLiteral("x"), 5)
                                                             : ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        for(const QString& k : keys.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            if(k == QLatin1String("Tab")) press(dlg.get(), Qt::Key_Tab);
            else if(k == QLatin1String("Backtab")) press(dlg.get(), Qt::Key_Backtab, Qt::ShiftModifier);
            else if(k == QLatin1String("Down")) press(dlg.get(), Qt::Key_Down);
            else press(dlg.get(), Qt::Key_Up);
        }
        const int focused = dlg->focusedOption();
        // the drawn highlight is on the focused row and on no other one
        const QImage img = render(dlg.get());
        const auto t = ExplorerDialogTheme::of(true);
        for(int i = 0; i < 3; ++i) {
            const QRect r = dlg->optionButton(i)->geometry();
            QCOMPARE(px(img, r.right() - 12, r.center().y()) == t.optionFill, i == focused);
        }
        press(dlg.get(), Qt::Key_Return);
        if(focused < 0) {   // the focus left the rows (it is on the window's own controls): Enter must not have chosen a row
            QVERIFY(dlg->result() != R::Replace);
            return;
        }
        const R expected[3] = {R::Replace, R::Skip, R::DecideEach};
        QCOMPARE(dlg->result(), expected[focused]);                        // the action sent is the one of the focused (highlighted) row
        if(dlg->result() == R::Replace) QVERIFY2(!keys.isEmpty(), "replace without any key pressed");
        if(keys.isEmpty()) QCOMPARE(dlg->result(), R::Skip);               // a bare Enter on the freshly opened page only skips
    }

    void spaceActsOnTheFocusedRowLikeEnter_data() {
        QTest::addColumn<int>("tabs");
        QTest::addColumn<int>("expected");
        QTest::newRow("opens on Ignorar") << 0 << int(ExplorerConflictDialog::Result::Skip);
        QTest::newRow("Tab to Comparar") << 1 << int(ExplorerConflictDialog::Result::DecideEach);
    }
    void spaceActsOnTheFocusedRowLikeEnter() {
        QFETCH(int, tabs);
        QFETCH(int, expected);
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        for(int i = 0; i < tabs; ++i) press(dlg.get(), Qt::Key_Tab);
        press(dlg.get(), Qt::Key_Space);
        QCOMPARE(int(dlg->result()), expected);
    }

    void pointerMovementMovesTheFocusSoEnterAndSpaceActOnTheRowUnderIt() {
        using R = ExplorerConflictDialog::Result;
        for(const int key : {int(Qt::Key_Space), int(Qt::Key_Return)}) {
            std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
            dlg->show();
            QMouseEvent move(QEvent::MouseMove, QPointF(30, 10), dlg->optionButton(2)->mapToGlobal(QPointF(30, 10)), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(dlg->optionButton(2), &move);          // the pointer moves over "Comparar"
            QCOMPARE(dlg->focusedOption(), 2);                              // highlight and focus moved together
            press(dlg.get(), key);
            QCOMPARE(dlg->result(), R::DecideEach);                         // (the old code sent the row focused by Tab, not the hovered one)
        }
    }

    void aPointerRestingUnderTheNewPageDoesNotMoveTheFocus() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        QEnterEvent enter(QPointF(30, 10), QPointF(30, 10), QPointF(30, 10));
        QApplication::sendEvent(dlg->optionButton(0), &enter);              // the pointer was already over "Substituir" when the page opened
        QCOMPARE(dlg->focusedOption(), 1);
        press(dlg.get(), Qt::Key_Return);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Skip);
    }

    void aHeldEnterDoesNotRepeatAndEscapeAfterTabCancels() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("x"), 5));
        dlg->show();
        QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);   // auto-repeat of a key held from before
        QApplication::sendEvent(dlg->focusWidget(), &repeat);
        QVERIFY(dlg->isVisible());                                           // not answered by the repeat
        press(dlg.get(), Qt::Key_Up);                                        // focus on "Substituir"
        QCOMPARE(dlg->focusedOption(), 0);
        press(dlg.get(), Qt::Key_Escape);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Cancel);     // Esc is a cancel, never the focused row
        QVERIFY(!dlg->isVisible());
    }

    void closeButtonIsACancelNeverAReplace() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        dlg->close();
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Cancel);
    }

    // ---- what the engine receives (askRename), driven through the real modal pages ---------------------------------------------------
    void engineGetsSkipFromABareEnterAndOverwriteOnlyFromAnExplicitReplace() {
        using A = Fm::FileOperationJob;
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::SKIP);
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::OVERWRITE);
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::CANCEL);              // Esc on the Replace row still cancels
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { d->close(); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::CANCEL);              // X
        }
    }

    void ignoreTheseFilesIsRememberedAndTheEnterDefaultOfTheManyPageIsTheSafeRow() {
        using A = Fm::FileOperationJob;
        ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                           {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
        QString headline;
        drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Return); });
        QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::SKIP);
        QCOMPARE(headline, QStringLiteral("O destino tem 2 arquivos com os mesmos nomes"));
        QVERIFY(!runsEventLoop([&] { QCOMPARE(fx.ask(QStringLiteral("b.txt")), A::SKIP); }));   // remembered: no second page
    }

    void cancelOnTheManyPageStopsAndOverwriteAllIsOnlyAnExplicitChoice() {
        using A = Fm::FileOperationJob;
        {
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::CANCEL);
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::OVERWRITE);
            QVERIFY(!runsEventLoop([&] { QCOMPARE(fx.ask(QStringLiteral("b.txt")), A::OVERWRITE); }));
        }
    }

    void theAnnouncedCountIncludesTheFilesInsideCollidingFolders() {
        // "Substituir todos" also overwrites what is inside the folders that exist on both sides: the headline counts those files.
        ConflictFixture fx({QStringLiteral("pasta/um.txt"), QStringLiteral("pasta/dois.txt"), QStringLiteral("pasta/novo.txt"), QStringLiteral("pasta/sub/tres.txt")},
                           {QStringLiteral("pasta/um.txt"), QStringLiteral("pasta/dois.txt"), QStringLiteral("pasta/sub/tres.txt"), QStringLiteral("pasta/so-destino.txt")},
                           {QStringLiteral("pasta")});
        fx.dialog->setCollisionLimitsForTesting(20000, 0);
        QString headline;
        drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Escape); });
        QCOMPARE(fx.ask(QStringLiteral("pasta/um.txt")), Fm::FileOperationJob::CANCEL);
        QCOMPARE(headline, QStringLiteral("O destino tem 3 arquivos com os mesmos nomes"));
        const QByteArrayList src{fx.root.filePath(QStringLiteral("src/pasta")).toUtf8()};
        const QByteArray dst = fx.root.filePath(QStringLiteral("dst1")).toUtf8();
        const auto exact = ExplorerTransferDialog::countCollisions(src, dst, 20000, 0);   // no time budget: a loaded machine must not make it inexact
        QCOMPARE(exact.collisions, 3);
        QVERIFY(!exact.truncated);
        // the bound counts every entry read: at exactly the number of entries it is still exact, one less is a lower bound
        QVERIFY(!ExplorerTransferDialog::countCollisions(src, dst, exact.visited, 0).truncated);
        const auto cut = ExplorerTransferDialog::countCollisions(src, dst, exact.visited - 1, 0);
        QVERIFY(cut.truncated);
        QVERIFY(cut.collisions <= 3);                                       // a lower bound (which entry is last depends on the directory order)
    }

    // ---- R-1/R-2: the count runs on the GUI thread with the job parked: bounded in entries AND time, and honest about it ---------------
    void aHugeSourceAgainstAnEmptyDestinationIsCutShortInsteadOfFreezingTheWindow() {
        QTemporaryDir root;
        QVERIFY(QDir().mkpath(root.filePath(QStringLiteral("src/grande"))));
        QVERIFY(QDir().mkpath(root.filePath(QStringLiteral("dst/grande"))));   // exists on both sides, but holds none of the names
        const int total = 30000;
        for(int i = 0; i < total; ++i) {
            const QByteArray path = root.filePath(QStringLiteral("src/grande/arquivo-%1").arg(i)).toUtf8();
            const int fd = ::open(path.constData(), O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
            QVERIFY(fd >= 0);
            ::close(fd);
        }
        const QByteArrayList src{root.filePath(QStringLiteral("src/grande")).toUtf8()};
        const QByteArray dst = root.filePath(QStringLiteral("dst")).toUtf8();
        QElapsedTimer t;
        t.start();
        const auto r = ExplorerTransferDialog::countCollisions(src, dst);
        QVERIFY2(t.elapsed() < 1500, qPrintable(QStringLiteral("took %1 ms").arg(t.elapsed())));
        QVERIFY(r.truncated);                       // 30 000 entries read > the 20 000 limit, although none of them exists in the destination
        QVERIFY2(r.visited <= 20000, qPrintable(QStringLiteral("visited %1").arg(r.visited)));
        QCOMPARE(r.collisions, 0);
        // The time budget cuts it too, whatever the entry limit says (0 = no entry limit).
        const auto timed = ExplorerTransferDialog::countCollisions(src, dst, 0, 1);
        QVERIFY(timed.truncated);
        QVERIFY2(timed.visited < total, qPrintable(QStringLiteral("visited %1").arg(timed.visited)));
        // Control: neither bound hit -> the whole tree was read and the answer is exact.
        const auto all = ExplorerTransferDialog::countCollisions(src, dst, 0, 0);
        QVERIFY(!all.truncated);
        QCOMPARE(all.visited, total + 1);
        QCOMPARE(all.collisions, 0);
    }

    void aTruncatedCountIsAnnouncedAsAtLeastNeverAsExact() {
        const QStringList names{QStringLiteral("pasta/a.txt"), QStringLiteral("pasta/b.txt"), QStringLiteral("pasta/c.txt"), QStringLiteral("pasta/d.txt"), QStringLiteral("pasta/e.txt")};
        {   // positive control: the whole tree fits the limits -> exact
            ConflictFixture fx(names, names, {QStringLiteral("pasta")});
            fx.dialog->setCollisionLimitsForTesting(20000, 0);
            QString headline;
            drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("pasta/a.txt")), Fm::FileOperationJob::CANCEL);
            QCOMPARE(headline, QStringLiteral("O destino tem 5 arquivos com os mesmos nomes"));
        }
        {   // the walk is cut after 4 entries (the folder and 3 files): 3 are known, there are more
            ConflictFixture fx(names, names, {QStringLiteral("pasta")});
            fx.dialog->setCollisionLimitsForTesting(4, 0);
            QString headline;
            drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("pasta/a.txt")), Fm::FileOperationJob::CANCEL);
            QCOMPARE(headline, QStringLiteral("Há pelo menos 3 arquivos com os mesmos nomes"));
        }
    }

    void collisionHeadlineAgreesInNumberAndStatesTheMinimum() {
        const auto h = [](int n, bool atLeast) {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::multiple(QStringLiteral("x"), n, nullptr, atLeast));
            return d->headline();
        };
        QCOMPARE(h(1, false), QStringLiteral("O destino tem 1 arquivo com o mesmo nome"));
        QCOMPARE(h(2, false), QStringLiteral("O destino tem 2 arquivos com os mesmos nomes"));
        QCOMPARE(h(1, true), QStringLiteral("Há pelo menos 1 arquivo com o mesmo nome"));
        QCOMPARE(h(2, true), QStringLiteral("Há pelo menos 2 arquivos com os mesmos nomes"));
        QCOMPARE(h(20000, true), QStringLiteral("Há pelo menos 20.000 arquivos com os mesmos nomes"));
        QCOMPARE(h(1234567, false), QStringLiteral("O destino tem 1.234.567 arquivos com os mesmos nomes"));
        // the longest sentence the limit itself can produce fits on one line (an elided headline keeps the full text only as a tooltip)
        std::unique_ptr<ExplorerConflictDialog> longest(ExplorerConflictDialog::multiple(QStringLiteral("x"), 20000, nullptr, true));
        QVERIFY2(longest->findChild<QLabel*>(QStringLiteral("conflictHeadline"))->toolTip().isEmpty(), "headline elided");
    }

    void aTruncatedCountBelowTwoStaysOnTheSingleFilePage() {
        // Cut short with 0 or 1 known collisions: nothing says "many", so the page of this one file is shown (as for any single conflict).
        ConflictFixture fx({QStringLiteral("pasta/a.txt"), QStringLiteral("pasta/b.txt"), QStringLiteral("pasta/c.txt"), QStringLiteral("pasta/d.txt")},
                           {QStringLiteral("pasta/a.txt")}, {QStringLiteral("pasta")});
        fx.dialog->setCollisionLimitsForTesting(3, 0);
        QString headline;
        drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Return); });
        QCOMPARE(fx.ask(QStringLiteral("pasta/a.txt")), Fm::FileOperationJob::SKIP);
        QVERIFY2(headline.startsWith(QStringLiteral("O destino já tem um arquivo chamado")), qPrintable(headline));
    }

    // ---- R-3: "Tentar novamente" only where a retry can succeed ---------------------------------------------------------------------
    void anErrorThatNoRetryCanFixOffersOnlyIgnoreAndCancel() {
        using A = Fm::Job::ErrorAction;
        const auto run = [](GQuark domain, int code, const QString& how, bool* hasRetry, bool* hasSkip) {
            DialogFixture fx;
            drivePage([&](ExplorerConflictDialog* d) {
                *hasRetry = d->retryButton() != nullptr;
                *hasSkip = d->skipButton() != nullptr;
                if(how == QLatin1String("enter")) press(d, Qt::Key_Return);
                else if(how == QLatin1String("cancel")) d->cancelButton()->click();
                else d->skipButton()->click();
            });
            GError* e = g_error_new_literal(domain, code, "Cannot copy a directory into itself!");
            const A got = fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE);
            g_error_free(e);
            return got;
        };
        bool retry = true, skip = false;
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, QStringLiteral("enter"), &retry, &skip), A::CONTINUE);   // the focus is on the harmless choice
        QVERIFY(!retry);
        QVERIFY(skip);
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, QStringLiteral("skip"), &retry, &skip), A::CONTINUE);
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, QStringLiteral("cancel"), &retry, &skip), A::ABORT);
        // control: a permission or I/O error can be fixed by the user and retried
        retry = false;
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, QStringLiteral("enter"), &retry, &skip), A::RETRY);
        QVERIFY(retry);
    }

    void skipCancelErrorPageHasNoRetryButtonAndKeepsTheLayout() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::error(QStringLiteral("Erro"), QStringLiteral("x"), {}, nullptr,
                                                                                 ExplorerConflictDialog::ErrorChoices::SkipCancel));
        dlg->show();
        QVERIFY(!dlg->retryButton());
        QVERIFY(dlg->skipButton() && dlg->cancelButton());
        QCOMPARE(dlg->skipButton()->text(), QStringLiteral("Ignorar"));
        QCOMPARE(dlg->cancelButton()->text(), QStringLiteral("Cancelar"));
        QVERIFY(dlg->skipButton()->geometry().right() < dlg->cancelButton()->geometry().left());
        QCOMPARE(dlg->skipButton()->geometry().right() + 1, dlg->chrome()->margin() + 318);   // the right edge of the measured "Tentar novamente" slot
        QCOMPARE(dlg->focusWidget(), dlg->skipButton());
    }

    // ---- R-5: a double click on "Substituir" must not answer the page that opens in its place ----------------------------------------
    void aDoubleClickOnSubstituirCannotAnswerTheNextPage() {
        using R = ExplorerConflictDialog::Result;
        ExplorerConflictDialog::setInputShieldMsForTesting(400);
        std::unique_ptr<ExplorerConflictDialog> a(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        a->show();
        QTest::qWait(450);                                                   // the user looked at page A and clicked "Substituir" (explicit)
        QTest::mouseClick(a->optionButton(0), Qt::LeftButton);
        QCOMPARE(a->result(), R::Replace);
        std::unique_ptr<ExplorerConflictDialog> b(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        b->show();                                                           // page B opens in the same place, the 2nd click of the double click follows
        QTest::mouseClick(b->optionButton(0), Qt::LeftButton);
        QTest::mouseDClick(b->optionButton(0), Qt::LeftButton);
        QVERIFY(b->isVisible());
        QCOMPARE(b->result(), R::Cancel);                                    // nothing was answered
        QTest::keyClick(b.get(), Qt::Key_Return);                            // nor does an Enter / Space typed meanwhile
        QTest::keyClick(b.get(), Qt::Key_Space);
        QVERIFY(b->isVisible());
        QTest::qWait(450);                                                   // positive control: after the shield the same click answers
        QTest::mouseClick(b->optionButton(0), Qt::LeftButton);
        QCOMPARE(b->result(), R::Replace);
        QVERIFY(!b->isVisible());
    }

    void theInputShieldCoversEveryAnsweringButtonButNeverEscapeOrClose() {
        using R = ExplorerConflictDialog::Result;
        ExplorerConflictDialog::setInputShieldMsForTesting(400);
        {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::error(QStringLiteral("Erro"), QStringLiteral("x"), {}, nullptr,
                                                                                   ExplorerConflictDialog::ErrorChoices::RetrySkipCancel));
            d->show();
            QTest::mouseClick(d->retryButton(), Qt::LeftButton);
            QTest::mouseClick(d->skipButton(), Qt::LeftButton);
            QTest::mouseClick(d->cancelButton(), Qt::LeftButton);
            QTest::keyClick(d.get(), Qt::Key_Return);
            QVERIFY(d->isVisible());
            QCOMPARE(d->result(), R::Cancel);
            QTest::qWait(450);
            QTest::mouseClick(d->retryButton(), Qt::LeftButton);
            QCOMPARE(d->result(), R::Retry);
        }
        {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::multiple(QStringLiteral("x"), 3));
            d->show();
            QTest::keyClick(d.get(), Qt::Key_Escape);                         // giving up is never held back
            QVERIFY(!d->isVisible());
            QCOMPARE(d->result(), R::Cancel);
        }
        {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
            d->show();
            QTest::keyClick(d.get(), Qt::Key_Down);                           // arrows only move the focus, also inside the shield
            QCOMPARE(d->focusedOption(), 2);
            d->close();
            QVERIFY(!d->isVisible());
        }
    }

    // ---- R-6/R-7: minimised progress window, and the progress window destroyed while a page is open -----------------------------------
    void aMinimisedProgressWindowIsRestoredBeforeAConflictOrErrorPage() {
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            fx.dialog->show();
            fx.dialog->showMinimized();
            QVERIFY(fx.dialog->isMinimized());
            bool minimisedWhilePageIsOpen = true;
            drivePage([&](ExplorerConflictDialog* d) { minimisedWhilePageIsOpen = fx.dialog->isMinimized(); press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), Fm::FileOperationJob::SKIP);
            QVERIFY(!minimisedWhilePageIsOpen);
        }
        {
            DialogFixture fx;
            fx.dialog->show();
            fx.dialog->showMinimized();
            QVERIFY(fx.dialog->isMinimized());
            bool minimisedWhilePageIsOpen = true;
            drivePage([&](ExplorerConflictDialog* d) { minimisedWhilePageIsOpen = fx.dialog->isMinimized(); d->cancelButton()->click(); });
            GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falhou");
            QCOMPARE(fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE), Fm::Job::ErrorAction::ABORT);
            g_error_free(e);
            QVERIFY(!minimisedWhilePageIsOpen);
        }
        {   // the comparison list too (wave 7): minimised window, "Deixe-me decidir", the list must find it restored
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            fx.dialog->show();
            drivePage([&fx](ExplorerConflictDialog* d) { fx.dialog->showMinimized(); press(d, Qt::Key_Down); press(d, Qt::Key_Return); });   // minimised while the first page is open
            bool minimisedWhileListIsOpen = true;
            driveList([&](ExplorerConflictListDialog* l) { minimisedWhileListIsOpen = fx.dialog->isMinimized(); l->cancelButton()->click(); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), Fm::FileOperationJob::CANCEL);
            QVERIFY(!minimisedWhileListIsOpen);
        }
    }

    void theProgressWindowDestroyedWhileAPageIsOpenCancelsWithoutAPageDeletedTwice() {
        using A = Fm::FileOperationJob;
        const auto destroyLater = [](std::function<void()> kill) { QTimer::singleShot(40, qApp, std::move(kill)); };
        {   // single-file page
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            destroyLater([&fx] { fx.dialog.reset(); });
            Fm::FilePath unused;
            const auto got = fx.dialog->askRename(fx.info(QStringLiteral("src/a.txt")), fx.info(QStringLiteral("dst1/a.txt")), unused);
            QCOMPARE(got, A::CANCEL);
            QVERIFY(!fx.dialog);
        }
        {   // many-files page
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            destroyLater([&fx] { fx.dialog.reset(); });
            Fm::FilePath unused;
            QCOMPARE(fx.dialog->askRename(fx.info(QStringLiteral("src/a.txt")), fx.info(QStringLiteral("dst1/a.txt")), unused), A::CANCEL);
            QVERIFY(!fx.dialog);
        }
        {   // error page
            DialogFixture fx;
            destroyLater([&fx] { fx.dialog.reset(); });
            GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falhou");
            QCOMPARE(fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE), Fm::Job::ErrorAction::ABORT);
            g_error_free(e);
            QVERIFY(!fx.dialog);
        }
        {   // the comparison page ("Conflito de Arquivo") opened by "Deixe-me decidir para cada arquivo"
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Down); press(d, Qt::Key_Return); });   // Ignorar -> Deixe-me decidir
            auto* watch = new QTimer(qApp);
            watch->setInterval(5);
            bool compareShown = false;
            QObject::connect(watch, &QTimer::timeout, watch, [&] {
                for(QWidget* w : QApplication::topLevelWidgets())
                    if(w->objectName() == QLatin1String("explorerTransferCompare") && w->isVisible()) {
                        compareShown = true;
                        watch->stop();
                        fx.dialog.reset();                                  // the owner dies inside the nested comparison loop
                        return;
                    }
            });
            watch->start();
            Fm::FilePath unused;
            QCOMPARE(fx.dialog->askRename(fx.info(QStringLiteral("src/a.txt")), fx.info(QStringLiteral("dst1/a.txt")), unused), A::CANCEL);
            delete watch;
            QVERIFY(compareShown);
            QVERIFY(!fx.dialog);
        }
    }

    // ---- error() by severity -------------------------------------------------------------------------------------------------------
    void errorsBelowModerateAreSwallowedWithoutAPage() {
        using Sev = Fm::Job::ErrorSeverity;
        DialogFixture fx;
        for(const Sev severity : {Sev::UNKNOWN, Sev::WARNING, Sev::MILD}) {
            GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "pasta ilegível");
            Fm::Job::ErrorAction got = Fm::Job::ErrorAction::ABORT;
            QPointer<QTimer> watchdog = drivePage([](ExplorerConflictDialog* d) { d->close(); });   // a page here is a failure: close it instead of hanging
            const bool ranLoop = runsEventLoop([&] { got = fx.dialog->error(e, severity); });
            delete watchdog.data();
            QVERIFY(!ranLoop);                                                       // no modal page, nothing to answer
            QCOMPARE(got, Fm::Job::ErrorAction::CONTINUE);                           // the copy goes on (never an abort of the whole job)
            g_error_free(e);
        }
    }

    // ---- Debug 6 (QA2 T1/T3): GLib's own texts reach the error page in the app's words -------------------------------------------------
    void glibErrorTextsAreRewrittenButOtherMessagesAreNot() {
        using F = QString;
        const auto tr = [](const char* s) { return QString::fromUtf8(s); };
        // GLib's English text, with the full path of the folder: only the folder's name is shown
        QCOMPARE(ExplorerTransferFormat::glibError(F(QStringLiteral("Error opening directory '/tmp/x/dirx': Permissão negada")), F()),
                 tr("Não foi possível abrir a pasta “dirx”: Permissão negada"));
        QCOMPARE(ExplorerTransferFormat::glibError(F(QStringLiteral("Error opening directory “/tmp/x/dir y/”: Permission denied")), F()),
                 tr("Não foi possível abrir a pasta “dir y”: Permission denied"));
        // splicing: the file being copied is named when known
        QCOMPARE(ExplorerTransferFormat::glibError(F(QStringLiteral("Error splicing file: No space left on device")), F(QStringLiteral("grande.bin"))),
                 tr("Não foi possível copiar o arquivo “grande.bin”: No space left on device"));
        QCOMPARE(ExplorerTransferFormat::glibError(F(QStringLiteral("Error splicing file: No space left on device")), F()),
                 tr("Não foi possível copiar o arquivo: No space left on device"));
        // the same text in the language GLib runs in: the pt-BR rendering "Erro ao unir o arquivo" is recognised through GLib's own catalogue
        const char* previous = ::setlocale(LC_MESSAGES, nullptr);
        const QByteArray saved = previous ? QByteArray(previous) : QByteArray("C");
        if(::setlocale(LC_MESSAGES, "pt_BR.UTF-8")) {
            const QString localized = QString::fromUtf8(g_dgettext("glib20", "Error splicing file: %s"));
            if(localized != QStringLiteral("Error splicing file: %s")) {
                QCOMPARE(ExplorerTransferFormat::glibError(QString(localized).replace(QStringLiteral("%s"), QStringLiteral("Não há espaço disponível no dispositivo")), F(QStringLiteral("a.bin"))),
                         tr("Não foi possível copiar o arquivo “a.bin”: Não há espaço disponível no dispositivo"));
            }
            ::setlocale(LC_MESSAGES, saved.constData());
        }
        // everything else is untouched
        for(const QString& other : {F(QStringLiteral("Cannot copy a directory into itself!")), F(QStringLiteral("Permissão negada")), F(QStringLiteral("Error splicing files in bulk")), F()})
            QCOMPARE(ExplorerTransferFormat::glibError(other, F(QStringLiteral("x"))), other);
    }
    void theErrorPageShowsTheRewrittenText() {
        for(const auto& c : {std::pair{QStringLiteral("Error opening directory '/tmp/q/dirx': Permissão negada"), QStringLiteral("Não foi possível abrir a pasta “dirx”: Permissão negada")},
                             std::pair{QStringLiteral("Error splicing file: Não há espaço disponível no dispositivo"), QStringLiteral("Não há espaço disponível no dispositivo")}}) {
            DialogFixture fx;
            QString shown;
            drivePage([&](ExplorerConflictDialog* d) { shown = d->headline(); d->skipButton()->click(); });
            GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, c.first.toUtf8().constData());
            fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE);
            g_error_free(e);
            QVERIFY2(shown.contains(c.second), qPrintable(QStringLiteral("page: '") + shown + QStringLiteral("'")));
            QVERIFY2(!shown.contains(QStringLiteral("Error ")) && !shown.contains(QStringLiteral("unir")), qPrintable(shown));
            if(c.first.contains(QStringLiteral("splicing"))) QVERIFY2(shown.startsWith(QStringLiteral("Não foi possível copiar o arquivo “")), qPrintable(shown));   // names the file being copied
        }
    }

    // ---- Debug 6 (QA2 T2): restoring from the Lixeira names the bin, not "trash:" / "/" ---------------------------------------------------
    void restoringFromTheLixeiraNamesTheBinInTheSummaryAndTheComparison() {
        Fm::FilePathList sources;
        sources.push_back(Fm::FilePath::fromUri("trash:///u2.txt"));
        Fm::FileOperation operation(Fm::FileOperation::UnTrash, sources);
        std::unique_ptr<ExplorerTransferDialog> dialog(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&operation)));
        QVERIFY(dialog);
        dialog->setSourceFiles(sources);
        dialog->setPrepared();
        auto* summary = dialog->findChild<QLabel*>(QStringLiteral("transferSummary"));
        QVERIFY(summary);
        const QString text = summary->text();
        QVERIFY2(text.contains(QStringLiteral("Lixeira")) && !text.contains(QStringLiteral("trash:")), qPrintable(text));
        // the folder of the item in the comparison list
        GFileInfo* gi = g_file_info_new();
        g_file_info_set_name(gi, "u2.txt");
        g_file_info_set_display_name(gi, "u2.txt");
        const Fm::FilePath item = Fm::FilePath::fromUri("trash:///u2.txt");
        const Fm::FileInfo trashed(Fm::GFileInfoPtr{gi, false}, item, item.parent());
        QCOMPARE(ExplorerTransferDialog::conflictFolderName(trashed), QStringLiteral("Lixeira"));
        ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
        QCOMPARE(ExplorerTransferDialog::conflictFolderName(fx.info(QStringLiteral("dst1/a.txt"))), QStringLiteral("dst1"));   // a normal folder keeps its name
    }

    void moderateErrorOffersRetryIgnoreAndCancelWithTheRightActions_data() {
        QTest::addColumn<int>("severity");
        QTest::addColumn<QString>("how");
        QTest::addColumn<int>("expected");
        using A = Fm::Job::ErrorAction;
        for(const auto sev : {Fm::Job::ErrorSeverity::MODERATE, Fm::Job::ErrorSeverity::SEVERE}) {
            const QString n = sev == Fm::Job::ErrorSeverity::MODERATE ? QStringLiteral("moderado") : QStringLiteral("grave");
            QTest::newRow(qPrintable(n + QStringLiteral(" Tentar novamente"))) << int(sev) << QStringLiteral("retry") << int(A::RETRY);
            QTest::newRow(qPrintable(n + QStringLiteral(" Ignorar"))) << int(sev) << QStringLiteral("skip") << int(A::CONTINUE);
            QTest::newRow(qPrintable(n + QStringLiteral(" Cancelar"))) << int(sev) << QStringLiteral("cancel") << int(A::ABORT);
            QTest::newRow(qPrintable(n + QStringLiteral(" Esc"))) << int(sev) << QStringLiteral("esc") << int(A::ABORT);
            QTest::newRow(qPrintable(n + QStringLiteral(" X"))) << int(sev) << QStringLiteral("close") << int(A::ABORT);
            QTest::newRow(qPrintable(n + QStringLiteral(" Enter (foco inicial)"))) << int(sev) << QStringLiteral("enter") << int(A::RETRY);
        }
    }
    void moderateErrorOffersRetryIgnoreAndCancelWithTheRightActions() {
        QFETCH(int, severity);
        QFETCH(QString, how);
        QFETCH(int, expected);
        DialogFixture fx;
        bool hasSkip = false;
        drivePage([&](ExplorerConflictDialog* d) {
            hasSkip = d->skipButton() && d->retryButton() && d->cancelButton();
            if(how == QLatin1String("retry")) d->retryButton()->click();
            else if(how == QLatin1String("skip")) d->skipButton()->click();
            else if(how == QLatin1String("cancel")) d->cancelButton()->click();
            else if(how == QLatin1String("esc")) press(d, Qt::Key_Escape);
            else if(how == QLatin1String("close")) d->close();
            else press(d, Qt::Key_Return);
        });
        GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falhou");
        const auto got = fx.dialog->error(e, Fm::Job::ErrorSeverity(severity));
        g_error_free(e);
        QVERIFY(hasSkip);
        QCOMPARE(int(got), expected);
    }

    void criticalErrorOnlyAcknowledges() {
        DialogFixture fx;
        bool onlyOk = false;
        QString okText;
        drivePage([&](ExplorerConflictDialog* d) {
            onlyOk = !d->retryButton() && !d->skipButton() && d->cancelButton();
            okText = d->cancelButton()->text();
            press(d, Qt::Key_Return);
        });
        GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "disco cheio");
        const auto got = fx.dialog->error(e, Fm::Job::ErrorSeverity::CRITICAL);
        g_error_free(e);
        QVERIFY(onlyOk);
        QCOMPARE(okText, QStringLiteral("OK"));
        QCOMPARE(got, Fm::Job::ErrorAction::ABORT);      // the job is already cancelled by the engine; there is nothing to retry
    }

    void errorMessageFromTheSystemIsSanitisedLikeFileNames() {
        DialogFixture fx;
        QString shown;
        drivePage([&](ExplorerConflictDialog* d) { shown = d->headline(); d->cancelButton()->click(); });
        GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falha em \xE2\x80\xAE" "txt.exe");   // U+202E right-to-left override
        fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE);
        g_error_free(e);
        QVERIFY(!shown.contains(QChar(0x202E)));
        QVERIFY(shown.contains(QChar(0xFFFD)));
    }

    // ---- "Manter ambos": names ------------------------------------------------------------------------------------------------------
    void numberedNamesHandleDotfilesFoldersAndMultipleExtensions_data() {
        QTest::addColumn<QByteArray>("name");
        QTest::addColumn<bool>("directory");
        QTest::addColumn<QByteArray>("expected");
        QTest::newRow("extension") << QByteArray("relatório.txt") << false << QByteArray("relatório (2).txt");
        QTest::newRow("no extension") << QByteArray("LEIAME") << false << QByteArray("LEIAME (2)");
        QTest::newRow("dotfile") << QByteArray(".bashrc") << false << QByteArray(".bashrc (2)");
        QTest::newRow("dotfile with extension") << QByteArray(".config.json") << false << QByteArray(".config (2).json");
        QTest::newRow("tar.gz") << QByteArray("backup.tar.gz") << false << QByteArray("backup (2).tar.gz");
        QTest::newRow("TAR.XZ") << QByteArray("Backup.TAR.xz") << false << QByteArray("Backup (2).TAR.xz");
        QTest::newRow("two dots") << QByteArray("a.b.c") << false << QByteArray("a.b (2).c");
        QTest::newRow("trailing dot") << QByteArray("a.") << false << QByteArray("a. (2)");
        QTest::newRow("folder with a dot") << QByteArray("relatório.2026") << true << QByteArray("relatório.2026 (2)");
        QTest::newRow("not utf-8") << QByteArray("caf\xE9.txt") << false << QByteArray("caf\xE9 (2).txt");
    }
    void numberedNamesHandleDotfilesFoldersAndMultipleExtensions() {
        QFETCH(QByteArray, name);
        QFETCH(bool, directory);
        QFETCH(QByteArray, expected);
        QCOMPARE(ExplorerConflictDialog::numberedNameBytes(name, 2, directory), expected);
        if(QString::fromUtf8(name).toUtf8() == name)
            QCOMPARE(ExplorerConflictDialog::numberedName(QString::fromUtf8(name), 2, directory), QString::fromUtf8(expected));
    }

    void keepBothUsesTheRealNameBytesAndTheFirstFreeNumber() {
        QTemporaryDir root;
        const QByteArray dir = root.path().toLocal8Bit();
        const auto touch = [&](const QByteArray& name) { const int fd = ::open(QByteArray(dir + "/" + name).constData(), O_CREAT | O_WRONLY, 0600); QVERIFY(fd >= 0); ::close(fd); };
        const auto target = [&](const QByteArray& name, bool isDir = false) {
            const Fm::FilePath existing = Fm::FilePath::fromLocalPath(QByteArray(dir + "/" + name).constData());
            return QByteArray(ExplorerTransferDialog::keepBothTarget(existing, isDir).baseName().get());
        };
        touch("caf\xE9.txt");                                    // invalid UTF-8: displayName() would alter it, the path bytes do not
        QCOMPARE(target("caf\xE9.txt"), QByteArray("caf\xE9 (2).txt"));
        touch("caf\xE9 (2).txt");
        touch("caf\xE9 (3).txt");
        QCOMPARE(target("caf\xE9.txt"), QByteArray("caf\xE9 (4).txt"));
        touch(".bashrc");
        QCOMPARE(target(".bashrc"), QByteArray(".bashrc (2)"));
        touch(".bashrc (2)");
        QCOMPARE(target(".bashrc"), QByteArray(".bashrc (3)"));
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("relatório.2026")));
        QCOMPARE(target("relatório.2026", true), QByteArray("relatório.2026 (2)"));
        touch("a.tar.gz");
        QCOMPARE(target("a.tar.gz"), QByteArray("a (2).tar.gz"));
        QVERIFY(::symlink("/nonexistent", QByteArray(dir + "/b (2).txt").constData()) == 0);   // a dangling link occupies the name as well
        touch("b.txt");
        QCOMPARE(target("b.txt"), QByteArray("b (3).txt"));
    }

    void conflictPagesFollowTheTheme() {
        for(const char* theme : {"dark", "light"}) {
            qputenv("EXPLORER_TRANSFER_THEME", theme);
            std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("x"), 3));
            dlg->show();
            const auto t = ExplorerDialogTheme::of(QByteArray(theme) == "dark");
            const QImage img = render(dlg.get());
            QCOMPARE(px(img, 10, 60), t.body);
            QCOMPARE(px(img, 224, 240), t.separator);                              // footer separator of the options page
        }
        qunsetenv("EXPLORER_TRANSFER_THEME");
    }

    // Capture only: with EXPLORER_TEST_ARTIFACTS set, renders the dialog in the states of the Windows frames (dark and light) into
    // <dir>/transfer-dialog-w5/*.png (DPR 1, grab); without it nothing is written. The series imitates the VM run (hog-slowed copy).

    // ---- the Windows comparison LIST (item 1 of wave 6): one list, check boxes per version, "Ignorar N arquivos com mesma data e tamanho" ----
    void listPageHasTheMeasuredStructure() {
        auto d = listDialog(vmFixture());
        QCOMPARE(ExplorerConflictListDialog::titleFor(12), QStringLiteral("12 Conflitos de arquivo no Total"));
        QCOMPARE(ExplorerConflictListDialog::titleFor(1), QStringLiteral("Conflito de Arquivo 1"));
        QCOMPARE(ExplorerConflictListDialog::titleFor(1500), QStringLiteral("1.500 Conflitos de arquivo no Total"));
        // visible frame 528 x 525 (VM: x 456..983, y 160..684)
        QCOMPARE(d->chrome()->visibleSize(), QSize(528, 525));
        QCOMPARE(d->itemCount(), 12);
        QCOMPARE(d->identicalCount(), 5);
        QCOMPARE(d->ignoreBox()->text(), QStringLiteral("Ignorar 5 arquivos com mesma data e tamanho"));
        QVERIFY(d->continueButton()->isEnabled());   // observed: Continuar is available with no box ticked
        QCOMPARE(d->continueButton()->text(), QStringLiteral("Continuar"));
        QCOMPARE(d->cancelButton()->text(), QStringLiteral("Cancelar"));
        const int m = d->chrome()->margin();
        QCOMPARE(d->continueButton()->geometry(), QRect(m + 326, m + 491, 91, 24));
        QCOMPARE(d->cancelButton()->geometry(), QRect(m + 425, m + 491, 91, 24));
        QCOMPARE(d->listView()->geometry(), QRect(m + 1, m + 144, 526, 337));
        QCOMPARE(d->sourceHeaderState(), Qt::Unchecked);
        QCOMPARE(d->destinationHeaderState(), Qt::Unchecked);
        QCOMPARE(d->visibleItemCount(), 12);
        // row boxes: 13 x 13 at x 26 / 268, 30 px under the row top, rows 104 px apart
        QCOMPARE(d->boxRect(0, true), QRect(26, 30, 13, 13));
        QCOMPARE(d->boxRect(0, false), QRect(268, 30, 13, 13));
        QCOMPARE(d->boxRect(2, true), QRect(26, 2 * 104 + 30, 13, 13));
    }
    void listPageDecisionsFollowTheMeasuredVmRun() {
        // The VM run: footer ticked (identical hidden); 03 source only, 04 destination only, 05 both, 07 none, 09 source only, 11 none,
        // 12 destination only. Result on disk: 03 replaced, 04 kept, 05 kept + "arq-05 (2).dat", 07 kept, 09 replaced, 11 kept, 12 kept.
        using R = ExplorerConflictDialog::Result;
        auto d = listDialog(vmFixture());
        d->setIgnoreIdentical(true);
        QCOMPARE(d->visibleItemCount(), 7);                         // 12 - 5 identical
        d->setKeep(2, true, false);   // arq-03
        d->setKeep(3, false, true);   // arq-04
        d->setKeep(4, true, true);    // arq-05
        d->setKeep(8, true, false);   // arq-09
        d->setKeep(11, false, true);  // arq-12
        QCOMPARE(d->sourceHeaderState(), Qt::PartiallyChecked);   // tri-state header over the visible rows
        QCOMPARE(d->destinationHeaderState(), Qt::PartiallyChecked);
        const auto dec = d->decisions();
        QCOMPARE(dec.size(), 12);
        const QMap<int, R> want{{0, R::Skip}, {1, R::Skip}, {2, R::Replace}, {3, R::Skip}, {4, R::KeepBoth}, {5, R::Skip}, {6, R::Skip},
                                {7, R::Skip}, {8, R::Replace}, {9, R::Skip}, {10, R::Skip}, {11, R::Skip}};
        for(int i = 0; i < 12; ++i) {
            QCOMPARE(dec[i].key, QStringLiteral("/dst/arq-%1.dat").arg(i + 1, 2, 10, QLatin1Char('0')));
            QCOMPARE(int(dec[i].result), int(want[i]));
        }
        // turning the footer off again brings the identical rows back and keeps what was ticked
        d->setIgnoreIdentical(false);
        QCOMPARE(d->visibleItemCount(), 12);
        QVERIFY(d->keepSource(2) && !d->keepDestination(2));
        QVERIFY(d->keepSource(4) && d->keepDestination(4));
        // nothing ticked on a hidden-or-not row is NEVER an overwrite
        auto fresh = listDialog(vmFixture());
        for(const auto& x : fresh->decisions()) QCOMPARE(int(x.result), int(R::Skip));
    }
    void listPageHeaderBoxesTickEveryVisibleRow() {
        auto d = listDialog(vmFixture());
        QTest::mouseClick(d->sourceHeaderBox(), Qt::LeftButton);
        QCOMPARE(d->sourceHeaderState(), Qt::Checked);
        for(int i = 0; i < 12; ++i) { QVERIFY(d->keepSource(i)); QVERIFY(!d->keepDestination(i)); }
        QTest::mouseClick(d->destinationHeaderBox(), Qt::LeftButton);
        for(const auto& x : d->decisions()) QCOMPARE(int(x.result), int(ExplorerConflictDialog::Result::KeepBoth));
        d->setKeep(3, false, true);
        QCOMPARE(d->sourceHeaderState(), Qt::PartiallyChecked);
        QTest::mouseClick(d->sourceHeaderBox(), Qt::LeftButton);        // partial -> all
        QCOMPARE(d->sourceHeaderState(), Qt::Checked);
        QTest::mouseClick(d->sourceHeaderBox(), Qt::LeftButton);        // all -> none
        QCOMPARE(d->sourceHeaderState(), Qt::Unchecked);
        QVERIFY(!d->keepSource(0));
        // a click on a row's box toggles that file only
        d->setKeep(3, false, false);
        QTest::mouseClick(d->listView(), Qt::LeftButton, Qt::NoModifier, d->boxRect(1, true).center());
        QVERIFY(d->keepSource(1) && !d->keepSource(0) && !d->keepSource(2));
    }
    void listPageScrollsByTheMeasuredWheelStep() {
        auto d = listDialog(vmFixture());
        QCOMPARE(d->scrollOffset(), 0);
        QWheelEvent e(QPointF(200, 100), QPointF(200, 100), QPoint(), QPoint(0, -360), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(d->listView(), &e);                  // 3 notches
        QVERIFY2(std::abs(d->scrollOffset() - 92) <= 1, qPrintable(QString::number(d->scrollOffset())));
        d->scrollTo(100000);
        QCOMPARE(d->scrollOffset(), 12 * 104 + 1 - 337);             // clamped to the end: the last separator is visible
        QVERIFY(d->boxRect(11, true).y() < 337);
    }
    void listPageEscGoesBackCancelCloseAndContinueMap() {
        using O = ExplorerConflictListDialog::Outcome;
        {   auto d = listDialog(vmFixture()); QTest::keyClick(d.get(), Qt::Key_Escape); QCOMPARE(d->outcome(), O::Back); }
        {   auto d = listDialog(vmFixture()); QTest::mouseClick(d->cancelButton(), Qt::LeftButton); QCOMPARE(d->outcome(), O::Cancel); }
        {   auto d = listDialog(vmFixture()); Q_EMIT d->chrome()->closeRequested(); QCOMPARE(d->outcome(), O::Cancel); }     // the window's close button
        {   auto d = listDialog(vmFixture()); QTest::mouseClick(d->continueButton(), Qt::LeftButton); QCOMPARE(d->outcome(), O::Continue); }
        auto one = listDialog({vmFixture().first()});
        QCOMPARE(one->itemCount(), 1);
    }
    void listPagePaintsBoxesBoldAndFooterLikeTheVm() {
        for(const bool dark : {true, false}) {
            qputenv("EXPLORER_TRANSFER_THEME", dark ? "dark" : "light");
            auto d = listDialog(vmFixture());
            d->setKeep(0, true, false);
            const QImage img = render(d.get());
            const int m = d->chrome()->margin();
            const ExplorerDialogTheme th = ExplorerDialogTheme::of(dark);
            const auto at = [&](QRect r, int dx, int dy) { return px(img, m + 1 + r.x() + dx, m + 144 + r.y() + dy); };
            // unchecked box: 1 px outline (#AAAAAA in the dark theme, measured); checked: accent fill with a tick
            const QRect off = d->boxRect(0, false), on = d->boxRect(0, true);
            QCOMPARE(at(off, 6, 0), dark ? QColor(170, 170, 170) : QColor(96, 96, 96));
            QCOMPARE(at(off, 6, 6), th.body);
            QCOMPARE(at(on, 6, 0), th.barFill);
            QCOMPARE(at(on, 6, 2), th.barFill);
            // row separators every 104 px
            QCOMPARE(px(img, m + 100, m + 144), th.separator);
            QCOMPARE(px(img, m + 100, m + 144 + 104), th.separator);
            // footer strip under the separator at y 481
            QCOMPARE(px(img, m + 5, m + 481), th.separator);
            QCOMPARE(px(img, m + 5, m + 500), dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
        }
        qputenv("EXPLORER_TRANSFER_THEME", "dark");
    }
    void listPageLongNamesAreElidedWithTheirTooltip() {
        auto items = vmFixture();
        const QString longName = QStringLiteral("relatorio-trimestral-final-revisado-2026-versao-definitiva-do-departamento-de-engenharia-civil-e-ambiental.xlsx");
        items[0].source.name = items[0].dest.name = longName;
        auto d = listDialog(items);
        d->hoverRowForTesting(0);
        QCOMPARE(d->listView()->toolTip(), longName);
    }

    // ---- the list is a decision about overwriting: the same safety rules as the three-choice page (focus == highlight, nothing marked = skip) ----
    void listPageOpensOnTheNonDestructiveButtonWithNothingMarked() {
        using O = ExplorerConflictListDialog::Outcome;
        auto d = listDialog(vmFixture());
        QCOMPARE(focusName(d.get()), QStringLiteral("conflictListCancel"));        // not on a check box: Space/Enter typed before looking marks nothing
        for(int i = 0; i < 12; ++i) QVERIFY(!d->keepSource(i) && !d->keepDestination(i));
        QCOMPARE(d->sourceHeaderState(), Qt::Unchecked);
        QCOMPARE(d->destinationHeaderState(), Qt::Unchecked);
        for(const auto& x : d->decisions()) QCOMPARE(int(x.result), int(R::Skip));
        pressList(d.get(), Qt::Key_Space);                                          // a bare Space presses the focused button: Cancelar
        QCOMPARE(d->outcome(), O::Cancel);
        for(const auto& x : d->decisions()) QCOMPARE(int(x.result), int(R::Skip));
        auto e = listDialog(vmFixture());
        pressList(e.get(), Qt::Key_Return);                                         // a bare Enter: Cancelar too (never Continuar, never a box)
        QCOMPARE(e->outcome(), O::Cancel);
        auto f = listDialog(vmFixture());
        QCOMPARE(f->continueButton()->isDefault(), false);                          // no default button: Enter is never routed to Continuar
    }
    void keyboardNeverReplacesOnTheListWithoutAnExplicitChoice_data() {
        QTest::addColumn<QString>("keys");
        for(const char* keys : {"", "Return", "Tab", "Tab,Return", "Tab,Tab,Return", "Tab,Tab,Tab,Return", "Tab,Tab,Tab,Tab,Return", "Backtab,Return",
                                "Backtab,Backtab,Return", "Backtab,Backtab,Backtab,Return", "Backtab,Backtab,Backtab,Backtab,Return", "Down,Return", "Up,Return",
                                "Left,Return", "Right,Return", "Tab,Down,Down,Return", "Tab,Right,Down,Return", "Tab,Tab,Tab,Down,Right,Return",
                                "Backtab,Right,Return", "Backtab,Backtab,Down,Left,Return", "Tab,Backtab,Return", "Return,Return,Return",
                                "Tab,Tab,Tab,Tab,Tab,Tab,Return", "Tab,Return,Tab,Return", "Down,Down,Down,Up,Left,Right,Return"})
            QTest::newRow(keys) << QString::fromLatin1(keys);
    }
    void keyboardNeverReplacesOnTheListWithoutAnExplicitChoice() {
        // No Space and no click anywhere: whatever Tab / Shift+Tab / arrows / Enter do, no box is marked, so every decision is Skip
        // (the engine gets SKIP for all) - Enter only ever presses the focused BUTTON, never a check box and never Continuar by default.
        QFETCH(QString, keys);
        for(const bool several : {true, false}) {
            auto d = listDialog(several ? vmFixture() : QVector<ExplorerConflictDialog::ConflictItem>{vmFixture().first()});
            QCoreApplication::processEvents();   // the page has settled (focus rings are live)
            for(const QString& k : keys.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                if(!d->isVisible()) break;
                if(k == QLatin1String("Tab")) pressList(d.get(), Qt::Key_Tab);
                else if(k == QLatin1String("Backtab")) pressList(d.get(), Qt::Key_Backtab, Qt::ShiftModifier);
                else if(k == QLatin1String("Down")) pressList(d.get(), Qt::Key_Down);
                else if(k == QLatin1String("Up")) pressList(d.get(), Qt::Key_Up);
                else if(k == QLatin1String("Left")) pressList(d.get(), Qt::Key_Left);
                else if(k == QLatin1String("Right")) pressList(d.get(), Qt::Key_Right);
                else pressList(d.get(), Qt::Key_Return);
            }
            for(int i = 0; i < d->itemCount(); ++i) QVERIFY2(!d->keepSource(i) && !d->keepDestination(i), qPrintable(QString::number(i)));
            QCOMPARE(d->sourceHeaderState(), Qt::Unchecked);
            QCOMPARE(d->destinationHeaderState(), Qt::Unchecked);
            for(const auto& x : d->decisions()) QCOMPARE(int(x.result), int(R::Skip));
        }
    }
    void spaceAndEnterActOnlyOnTheFocusedControl() {
        using O = ExplorerConflictListDialog::Outcome;
        {   // Space on the destination header marks the destination column and nothing else
            auto d = listDialog(vmFixture());
            QCoreApplication::processEvents();
            QVERIFY(tabTo(d.get(), "conflictDestinationAll"));
            pressList(d.get(), Qt::Key_Space);
            QCOMPARE(d->destinationHeaderState(), Qt::Checked);
            QCOMPARE(d->sourceHeaderState(), Qt::Unchecked);
            QVERIFY(!d->ignoreBox()->isChecked());
            for(const auto& x : d->decisions()) QCOMPARE(int(x.result), int(R::Skip));   // destination only = keep what is there
        }
        {   // Enter on a check box does not mark it (Enter presses buttons) and does not press Continuar either
            auto d = listDialog(vmFixture());
            QCoreApplication::processEvents();
            QVERIFY(tabTo(d.get(), "conflictSourceAll"));
            pressList(d.get(), Qt::Key_Return);
            QCOMPARE(d->sourceHeaderState(), Qt::Unchecked);
            QVERIFY(d->isVisible());
            QVERIFY(tabTo(d.get(), "conflictList"));
            pressList(d.get(), Qt::Key_Return);
            for(int i = 0; i < 12; ++i) QVERIFY(!d->keepSource(i) && !d->keepDestination(i));
            QVERIFY(d->isVisible());
        }
        {   // Enter on Continuar continues; a held Enter does not repeat
            auto d = listDialog(vmFixture());
            QCoreApplication::processEvents();
            QVERIFY(tabTo(d.get(), "conflictContinue"));
            QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);
            QApplication::sendEvent(d->focusWidget(), &repeat);
            QVERIFY(d->isVisible());
            pressList(d.get(), Qt::Key_Return);
            QCOMPARE(d->outcome(), O::Continue);
            for(const auto& x : d->decisions()) QCOMPARE(int(x.result), int(R::Skip));   // nothing was marked: Continuar skips everything
        }
        {   // Esc is Back from any focus (never the focused control)
            auto d = listDialog(vmFixture());
            QCoreApplication::processEvents();
            QVERIFY(tabTo(d.get(), "conflictContinue"));
            pressList(d.get(), Qt::Key_Escape);
            QCOMPARE(d->outcome(), O::Back);
        }
        {   // the positive control: an explicit mark (Space on the source cell) then Continuar replaces exactly that file
            auto d = listDialog(vmFixture());
            QCoreApplication::processEvents();
            QVERIFY(tabTo(d.get(), "conflictList"));
            pressList(d.get(), Qt::Key_Space);                                        // the ring is on row 0, source box
            QVERIFY(d->keepSource(0) && !d->keepDestination(0));
            pressList(d.get(), Qt::Key_Down);
            pressList(d.get(), Qt::Key_Right);
            pressList(d.get(), Qt::Key_Space);                                        // row 1, destination box
            QVERIFY(!d->keepSource(1) && d->keepDestination(1));
            QVERIFY(tabTo(d.get(), "conflictContinue"));
            pressList(d.get(), Qt::Key_Return);
            QCOMPARE(d->outcome(), ExplorerConflictListDialog::Outcome::Continue);
            const auto dec = d->decisions();
            QCOMPARE(int(dec[0].result), int(R::Replace));
            for(int i = 1; i < 12; ++i) QCOMPARE(int(dec[i].result), int(R::Skip));
        }
    }
    void spaceOnTheListActsOnlyOnACellWhoseRingIsDrawn() {
        auto d = listDialog(vmFixture());
        QCoreApplication::processEvents();
        // focus by the mouse on an empty part of the list: no ring, so a Space must not mark a cell nobody can see
        QTest::mouseClick(d->listView(), Qt::LeftButton, Qt::NoModifier, QPoint(150, 60));
        QCOMPARE(focusName(d.get()), QStringLiteral("conflictList"));
        pressList(d.get(), Qt::Key_Space);
        for(int i = 0; i < 12; ++i) QVERIFY(!d->keepSource(i) && !d->keepDestination(i));
        pressList(d.get(), Qt::Key_Space);                                            // the first key only brought the ring back
        QVERIFY(d->keepSource(0));
        // a cell scrolled out of view: Space scrolls it back instead of marking it
        d->setKeep(0, false, false);
        d->scrollTo(5 * 104);
        pressList(d.get(), Qt::Key_Space);
        QVERIFY(!d->keepSource(0));
        QVERIFY(d->scrollOffset() < 5 * 104);
        pressList(d.get(), Qt::Key_Space);
        QVERIFY(d->keepSource(0));
        // the ring's row hidden by "Ignorar N arquivos...": the key reveals a visible cell, it does not touch the hidden one
        d->setKeep(0, false, false);
        d->setIgnoreIdentical(true);                                                  // rows 1, 2, 6, 8, 10 (1-based) are identical = hidden: row 0 is arq-01
        QVERIFY(d->visibleItemCount() == 7);
        pressList(d.get(), Qt::Key_Space);
        QVERIFY(!d->keepSource(0));
    }
    void aClickOrKeyAimedAtThePreviousPageCannotMarkOrPressAnythingOnTheList() {
        using O = ExplorerConflictListDialog::Outcome;
        ExplorerConflictDialog::setInputShieldMsForTesting(400);
        {
            auto d = listDialog(vmFixture());
            QTest::mouseClick(d->listView(), Qt::LeftButton, Qt::NoModifier, d->boxRect(0, true).center());
            QTest::mouseDClick(d->listView(), Qt::LeftButton, Qt::NoModifier, d->boxRect(1, true).center());
            QTest::mouseClick(d->sourceHeaderBox(), Qt::LeftButton);
            QTest::mouseClick(d->ignoreBox(), Qt::LeftButton);
            pressList(d.get(), Qt::Key_Return);
            pressList(d.get(), Qt::Key_Space);
            QTest::mouseClick(d->continueButton(), Qt::LeftButton);
            QTest::mouseClick(d->cancelButton(), Qt::LeftButton);
            QVERIFY(d->isVisible());                                                  // nothing answered
            for(int i = 0; i < 12; ++i) QVERIFY(!d->keepSource(i) && !d->keepDestination(i));
            QCOMPARE(d->sourceHeaderState(), Qt::Unchecked);
            QVERIFY(!d->ignoreBox()->isChecked());
            QTest::qWait(450);                                                        // the shield is over: the same click now acts
            QTest::mouseClick(d->listView(), Qt::LeftButton, Qt::NoModifier, d->boxRect(0, true).center());
            QVERIFY(d->keepSource(0));
            QTest::mouseClick(d->continueButton(), Qt::LeftButton);
            QCOMPARE(d->outcome(), O::Continue);
        }
        {   // Esc and the window's close button are never held back
            auto d = listDialog(vmFixture());
            QTest::keyClick(d.get(), Qt::Key_Escape);
            QCOMPARE(d->outcome(), O::Back);
            auto e = listDialog(vmFixture());
            Q_EMIT e->chrome()->closeRequested();
            QCOMPARE(e->outcome(), O::Cancel);
        }
        {   // keyboard navigation is not held back either
            auto d = listDialog(vmFixture());
            pressList(d.get(), Qt::Key_Tab);
            QVERIFY(focusName(d.get()) != QStringLiteral("conflictListCancel"));
        }
        ExplorerConflictDialog::setInputShieldMsForTesting(0);
    }

    // ---- W7R-08: the texts of the conflict pages go through tr() (a catalogue can translate them) -----------------------------------
    void theConflictPagesTextsGoThroughTr() {
        TagTranslator tag;
        QVERIFY(QCoreApplication::installTranslator(&tag));
        const auto texts = [](QWidget* w) {
            QStringList out;
            for(auto* l : w->findChildren<QLabel*>()) if(l->objectName() != QLatin1String("conflictSourceFolder") && l->objectName() != QLatin1String("conflictDestinationFolder") && !l->text().isEmpty()) out << l->text();
            for(auto* b : w->findChildren<QAbstractButton*>()) if(!b->text().isEmpty()) out << b->text();
            return out;
        };
        const auto untagged = [&](QWidget* w, const QString& ctx) {
            QStringList bad;
            for(const QString& t : texts(w)) if(t != QStringLiteral("x") && !t.startsWith(QStringLiteral("<") + ctx + QStringLiteral(">"))) bad << t;   // ("x": the summary the caller passes in)
            return bad;
        };
        {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::multiple(QStringLiteral("x"), 3, nullptr, true));
            QVERIFY2(d->headline().startsWith(QStringLiteral("<ExplorerConflictDialog>")), qPrintable(d->headline()));
            const QStringList bad = untagged(d.get(), QStringLiteral("ExplorerConflictDialog"));
            QVERIFY2(bad.isEmpty(), qPrintable(bad.join(QLatin1Char('|'))));
        }
        {
            ExplorerConflictDialog::FileFacts f{QStringLiteral("a.txt"), QStringLiteral("src"), 10, QDateTime(QDate(2026, 1, 2), QTime(3, 4))};
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::single(QStringLiteral("x"), f, f, nullptr));
            QVERIFY2(d->headline().startsWith(QStringLiteral("<ExplorerConflictDialog>")), qPrintable(d->headline()));
            std::unique_ptr<ExplorerConflictDialog> e(ExplorerConflictDialog::error(QStringLiteral("t"), QStringLiteral("m"), f, nullptr, ExplorerConflictDialog::ErrorChoices::RetrySkipCancel));
            for(QAbstractButton* b : e->findChildren<QAbstractButton*>()) if(!b->text().isEmpty()) QVERIFY2(b->text().startsWith(QStringLiteral("<ExplorerConflictDialog>")), qPrintable(b->text()));
        }
        {
            auto d = listDialog(vmFixture());
            const QStringList bad = untagged(d.get(), QStringLiteral("ExplorerConflictListDialog"));
            QVERIFY2(bad.isEmpty(), qPrintable(bad.join(QLatin1Char('|'))));
            QVERIFY(!texts(d.get()).isEmpty());
        }
        QCoreApplication::removeTranslator(&tag);
    }

    // ---- L-3 / L-4 -------------------------------------------------------------------------------------------------------------------
    void onlyTheLeftButtonMarksABoxInTheList() {
        ExplorerConflictDialog::setInputShieldMsForTesting(0);
        auto d = listDialog(vmFixture());
        for(const Qt::MouseButton b : {Qt::RightButton, Qt::MiddleButton, Qt::BackButton})
            QTest::mouseClick(d->listView(), b, Qt::NoModifier, d->boxRect(0, true).center());
        QVERIFY(!d->keepSource(0) && !d->keepDestination(0));   // nothing was marked
        QTest::mouseClick(d->listView(), Qt::LeftButton, Qt::NoModifier, d->boxRect(0, true).center());
        QVERIFY(d->keepSource(0));                              // control: the primary button does
    }
    void theHeaderNamesTheFolderOrCountsThemWhenTheRowsComeFromSeveral() {
        auto folderText = [](ExplorerConflictListDialog* d, const char* name) { return d->findChild<QLabel*>(QString::fromLatin1(name))->text(); };
        {
            auto d = listDialog(vmFixture());   // every row from "srcc" to "dstc"
            QCOMPARE(folderText(d.get(), "conflictSourceFolder"), QStringLiteral("srcc"));
            QCOMPARE(folderText(d.get(), "conflictDestinationFolder"), QStringLiteral("dstc"));
        }
        {
            auto items = vmFixture();
            items[3].source.folder = QStringLiteral("outra");   // a search result: sources from two folders
            items[5].source.folder = QStringLiteral("terceira");
            auto d = listDialog(items);
            QCOMPARE(folderText(d.get(), "conflictSourceFolder"), QStringLiteral("3 pastas de origem"));
            QCOMPARE(folderText(d.get(), "conflictDestinationFolder"), QStringLiteral("dstc"));   // still one destination
        }
    }

    // ---- the decision reaches the ENGINE with the right file (real FileOperation, real dialog, scripted pages) ----
    void engineGetsTheDecisionOfEachFileFromTheList() {
        EngineRun run;
        int choicePages = 0, lists = 0;
        QVector<ExplorerConflictDialog::ConflictItem> seen;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) { ++choicePages; return k == ExplorerConflictDialog::Kind::Multiple ? R::DecideEach : R::Cancel; };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>* out) {
            ++lists;
            seen = items;
            const QMap<QString, R> choose{{QStringLiteral("a.dat"), R::Replace}, {QStringLiteral("b.dat"), R::Skip}, {QStringLiteral("c.dat"), R::KeepBoth},
                                          {QStringLiteral("d.dat"), R::Skip}, {QStringLiteral("e.dat"), R::Replace}};
            for(const auto& it : items) out->append({it.key, choose.value(it.dest.name, R::Cancel)});
            return ExplorerConflictDialog::ListOutcome::Continue;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const bool done = run.copy();
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        QCOMPARE(choicePages, 1);                 // "O destino tem 5 arquivos com os mesmos nomes" once
        QCOMPARE(lists, 1);                       // ONE list for all of them, not one page per file
        QCOMPARE(seen.size(), 5);
        for(int i = 0; i < 5; ++i) {
            QCOMPARE(seen[i].dest.name, run.names[i]);
            QCOMPARE(seen[i].key, ExplorerTransferDialog::conflictKey((run.src + QLatin1Char('/') + run.names[i]).toLocal8Bit(), (run.dst + QLatin1Char('/') + run.names[i]).toLocal8Bit()));
            QCOMPARE(seen[i].source.size, quint64(run.srcData(run.names[i]).size()));
            QCOMPARE(seen[i].dest.size, quint64(run.dstData(run.names[i]).size()));
            QCOMPARE(seen[i].source.folder, QStringLiteral("src"));
            QCOMPARE(seen[i].dest.folder, QStringLiteral("dst"));
        }
        // what the ENGINE did, file by file
        QCOMPARE(run.read(QStringLiteral("a.dat")), run.srcData(QStringLiteral("a.dat")));      // Replace
        QCOMPARE(run.read(QStringLiteral("b.dat")), run.dstData(QStringLiteral("b.dat")));      // Skip
        QCOMPARE(run.read(QStringLiteral("c.dat")), run.dstData(QStringLiteral("c.dat")));      // KeepBoth: the old one stays ...
        QCOMPARE(run.read(QStringLiteral("c (2).dat")), run.srcData(QStringLiteral("c.dat")));  // ... and the copy is numbered
        QCOMPARE(run.read(QStringLiteral("d.dat")), run.dstData(QStringLiteral("d.dat")));      // Skip
        QCOMPARE(run.read(QStringLiteral("e.dat")), run.srcData(QStringLiteral("e.dat")));      // Replace
    }
    void escOnTheListGoesBackToTheChoicePageAndNothingIsOverwrittenByDefault() {
        EngineRun run;
        int choicePages = 0, lists = 0;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind) { ++choicePages; return choicePages == 1 ? R::DecideEach : R::Skip; };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>&, QVector<ExplorerConflictDialog::Decision>*) { ++lists; return ExplorerConflictDialog::ListOutcome::Back; };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const bool done = run.copy();
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        QCOMPARE(lists, 1);
        QCOMPARE(choicePages, 2);                 // Esc on the list returned to the three-choice page, where the user then chose "Ignorar"
        for(const QString& n : run.names) QCOMPARE(run.read(n), run.dstData(n));
        QVERIFY(!QFile::exists(run.dst + QStringLiteral("/a (2).dat")));
    }
    // ---- M-1: the conflict key is (source, destination): same-named sources never share a decision ----------------------------------
    void theConflictKeyIsTheSourceAndTheDestinationInRawBytes() {
        using T = ExplorerTransferDialog;
        QCOMPARE(T::conflictKey("/a//x.txt", "/d//x.txt/"), T::conflictKey("/a/x.txt", "/d/x.txt"));   // the same places
        QVERIFY(T::conflictKey("/a/x.txt", "/d/x.txt") != T::conflictKey("/b/x.txt", "/d/x.txt"));    // two sources, one destination
        QVERIFY(T::conflictKey("/a/x.txt", "/d/x.txt") != T::conflictKey("/a/x.txt", "/e/x.txt"));    // one source, two destinations
        QVERIFY(T::conflictKey("/d/x.txt", "/a/x.txt") != T::conflictKey("/a/x.txt", "/d/x.txt"));    // order matters
        // names that are not UTF-8 stay distinct (fromUtf8 would turn both into U+FFFD) and distinct from the literal U+FFFD
        QVERIFY(T::conflictKey("/s/x\xff.txt", "/d/x\xff.txt") != T::conflictKey("/s/x\xfe.txt", "/d/x\xfe.txt"));
        QVERIFY(T::conflictKey("/s/x\xff.txt", "/d/x.txt") != T::conflictKey("/s/x\xfe.txt", "/d/x.txt"));
        QVERIFY(T::conflictKey("/s/x\xff.txt", "/d/x.txt") != T::conflictKey("/s/x\xef\xbf\xbd.txt", "/d/x.txt"));
        QVERIFY(T::conflictKey("/s/x.txt", "/d/ab") != T::conflictKey("/s/x.txtab", "/d/"));          // the boundary is not ambiguous
        QVERIFY(T::conflictKey("/a/b", "/c") != T::conflictKey("/a", "/b/c"));
    }

    void twoSourcesWithTheSameNameKeepTheirOwnDecisionThroughTheEngine_data() {
        QTest::addColumn<bool>("move");
        QTest::addColumn<int>("first");    // R of the row of /a/x.txt
        QTest::addColumn<int>("second");   // R of the row of /b/x.txt
        QTest::addColumn<QByteArray>("dstAfter");
        QTest::addColumn<bool>("aLeft");   // /a/x.txt still where it was
        QTest::addColumn<bool>("bLeft");
        const int S = int(R::Skip), P = int(R::Replace), K = int(R::KeepBoth);
        // the data-loss case: Ignorar on the first, Substituir on the second, Mover. /a/x.txt must stay in /a
        QTest::newRow("move Ignorar,Substituir") << true << S << P << QByteArray("B-new") << true << false;
        QTest::newRow("move Substituir,Ignorar") << true << P << S << QByteArray("A-new") << false << true;
        QTest::newRow("move Substituir,Substituir") << true << P << P << QByteArray("A-new") << false << true;   // the 2nd is left alone, never over the 1st
        QTest::newRow("move Ignorar,Ignorar") << true << S << S << QByteArray("DST") << true << true;
        QTest::newRow("move Manter ambos,Substituir") << true << K << P << QByteArray("B-new") << false << false;
        QTest::newRow("copy Ignorar,Substituir") << false << S << P << QByteArray("B-new") << true << true;
        QTest::newRow("copy Substituir,Ignorar") << false << P << S << QByteArray("A-new") << true << true;
        QTest::newRow("copy Substituir,Substituir") << false << P << P << QByteArray("A-new") << true << true;
    }
    void twoSourcesWithTheSameNameKeepTheirOwnDecisionThroughTheEngine() {
        QFETCH(bool, move);
        QFETCH(int, first);
        QFETCH(int, second);
        QFETCH(QByteArray, dstAfter);
        QFETCH(bool, aLeft);
        QFETCH(bool, bLeft);
        SameNameRun run;
        const QByteArray a = run.base() + "/a/x.txt", b = run.base() + "/b/x.txt", d = run.dst + "/x.txt";
        QVERIFY(run.put(a, "A-new") && run.put(b, "B-new") && run.put(d, "DST"));
        run.sources = {a, b};
        int lists = 0;
        QVector<ExplorerConflictDialog::ConflictItem> seen;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) { return k == ExplorerConflictDialog::Kind::Multiple ? R::DecideEach : R::Cancel; };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>* out) {
            ++lists;
            seen = items;
            for(int i = 0; i < items.size(); ++i) out->append({items[i].key, i == 0 ? R(first) : R(second)});
            return ExplorerConflictDialog::ListOutcome::Continue;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const bool done = run.run(move);
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        QCOMPARE(lists, 1);
        QCOMPARE(seen.size(), 2);                        // two rows, one per source
        QCOMPARE(seen[0].source.folder, QStringLiteral("a"));
        QCOMPARE(seen[1].source.folder, QStringLiteral("b"));
        QCOMPARE(SameNameRun::slurp(d), dstAfter);       // (the data-loss assertions first: they are the behaviour, the key is the means)
        QCOMPARE(run.exists(a), aLeft);
        QCOMPARE(run.exists(b), bLeft);
        if(aLeft) QCOMPARE(SameNameRun::slurp(a), QByteArray("A-new"));   // what stays is untouched
        if(bLeft) QCOMPARE(SameNameRun::slurp(b), QByteArray("B-new"));
        if(first == int(R::KeepBoth)) QCOMPARE(SameNameRun::slurp(run.dst + "/x (2).txt"), QByteArray("A-new"));   // numbered, nothing lost
        QVERIFY(seen[0].key != seen[1].key);
    }

    void namesThatAreNotUtf8KeepTheirOwnRowAndDecision() {
        // x\xff.txt and x\xfe.txt both read back as "x\uFFFD.txt": one key for both made the first answer valid for the second
        SameNameRun run;
        const QByteArray n1 = "x\xff.txt", n2 = "x\xfe.txt";
        if(!run.put(run.base() + "/s/" + n1, "S1")) QSKIP("this file system refuses names that are not UTF-8");
        QVERIFY(run.put(run.base() + "/s/" + n2, "S2"));
        QVERIFY(run.put(run.dst + "/" + n1, "D1") && run.put(run.dst + "/" + n2, "D2"));
        run.sources = {run.base() + "/s/" + n1, run.base() + "/s/" + n2};
        QVector<ExplorerConflictDialog::ConflictItem> seen;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) { return k == ExplorerConflictDialog::Kind::Multiple ? R::DecideEach : R::Cancel; };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>* out) {
            seen = items;
            for(int i = 0; i < items.size(); ++i) out->append({items[i].key, i == 0 ? R::Skip : R::Replace});
            return ExplorerConflictDialog::ListOutcome::Continue;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const bool done = run.run(false);
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        QCOMPARE(seen.size(), 2);                        // both are in the list although QFileInfo(QString) cannot find them
        QVERIFY(seen[0].key != seen[1].key);
        QCOMPARE(SameNameRun::slurp(run.dst + "/" + n1), QByteArray("D1"));   // Ignorar
        QCOMPARE(SameNameRun::slurp(run.dst + "/" + n2), QByteArray("S2"));   // Substituir
    }

    void symbolicLinksAreKeyedByTheLinkNotByWhereTheyPoint() {
        // /a/l and /b/l are links to the SAME file: the same target must not make them one row (nor the target's path the key)
        SameNameRun run;
        const QByteArray target = run.base() + "/target.txt", other = run.base() + "/other.txt";
        QVERIFY(run.put(target, "T") && run.put(other, "O"));
        QDir().mkpath(QString::fromLocal8Bit(run.base() + "/a"));
        QDir().mkpath(QString::fromLocal8Bit(run.base() + "/b"));
        QVERIFY(::symlink(target.constData(), QByteArray(run.base() + "/a/l").constData()) == 0);
        QVERIFY(::symlink(target.constData(), QByteArray(run.base() + "/b/l").constData()) == 0);
        QVERIFY(::symlink(other.constData(), QByteArray(run.dst + "/l").constData()) == 0);
        run.sources = {run.base() + "/a/l", run.base() + "/b/l"};
        QVector<ExplorerConflictDialog::ConflictItem> seen;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) { return k == ExplorerConflictDialog::Kind::Multiple ? R::DecideEach : R::Cancel; };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>* out) {
            seen = items;
            for(int i = 0; i < items.size(); ++i) out->append({items[i].key, R::Skip});   // nothing is replaced
            return ExplorerConflictDialog::ListOutcome::Continue;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const bool done = run.run(false);
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        QCOMPARE(seen.size(), 2);
        QVERIFY(seen[0].key != seen[1].key);
        QCOMPARE(seen[0].key, ExplorerTransferDialog::conflictKey(run.base() + "/a/l", run.dst + "/l"));
        QCOMPARE(seen[1].key, ExplorerTransferDialog::conflictKey(run.base() + "/b/l", run.dst + "/l"));
        char buf[512];
        const ssize_t n = ::readlink(QByteArray(run.dst + "/l").constData(), buf, sizeof buf);
        QCOMPARE(QByteArray(buf, int(n)), other);       // the destination link was left as it was
    }

    // ---- M-2: the list of the colliding files is bounded like the count (the window must not freeze on a huge selection) -------------
    void theListOfCollisionsStopsAtTheEntryLimitAndTheHeadlineSaysAtLeast() {
        QStringList names;
        for(int i = 0; i < 12; ++i) names << QStringLiteral("a%1.txt").arg(i, 2, 10, QLatin1Char('0'));
        {
            ConflictFixture fx(names, names, names);
            fx.dialog->setCollisionLimitsForTesting(5, 0);
            QString headline;
            drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(names[0]), Fm::FileOperationJob::CANCEL);
            QCOMPARE(headline, QStringLiteral("Há pelo menos 5 arquivos com os mesmos nomes"));
        }
        {
            ConflictFixture fx(names, names, names);
            fx.dialog->setCollisionLimitsForTesting(5, 0);
            int listed = -1;
            ExplorerConflictDialog::Script script;
            script.choicePage = [&](ExplorerConflictDialog::Kind) { return R::DecideEach; };
            script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>*) {
                listed = int(items.size());
                return ExplorerConflictDialog::ListOutcome::Cancel;
            };
            ExplorerConflictDialog::setScriptForTesting(&script);
            QCOMPARE(fx.ask(names[0]), Fm::FileOperationJob::CANCEL);
            ExplorerConflictDialog::setScriptForTesting(nullptr);
            QCOMPARE(listed, 5);                         // the first 5 sources only; the engine asks about the others one by one
        }
        {   // without limits the whole list is there (control)
            ConflictFixture fx(names, names, names);
            fx.dialog->setCollisionLimitsForTesting(0, 0);
            int listed = -1;
            ExplorerConflictDialog::Script script;
            script.choicePage = [&](ExplorerConflictDialog::Kind) { return R::DecideEach; };
            script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>*) {
                listed = int(items.size());
                return ExplorerConflictDialog::ListOutcome::Cancel;
            };
            ExplorerConflictDialog::setScriptForTesting(&script);
            fx.ask(names[0]);
            ExplorerConflictDialog::setScriptForTesting(nullptr);
            QCOMPARE(listed, 12);
        }
    }
    void aHugeSelectionIsCutByTheTimeBudgetToo() {
        QStringList names;
        for(int i = 0; i < 6000; ++i) names << QStringLiteral("f%1.txt").arg(i, 5, 10, QLatin1Char('0'));
        ConflictFixture fx(names, names, names);
        fx.dialog->setCollisionLimitsForTesting(0, 1);   // no entry limit, 1 ms
        int listed = -1;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind) { return R::DecideEach; };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>*) {
            listed = int(items.size());
            return ExplorerConflictDialog::ListOutcome::Cancel;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        fx.ask(names[0]);
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY2(listed >= 1 && listed < 6000, qPrintable(QStringLiteral("listed %1").arg(listed)));
    }

    // ---- L-2: Esc on the one-row list, even after "decidir", goes back to the three-choice page and never cancels the operation ------
    void escOnAOneRowListAfterContinuarReturnsToTheThreeChoicePageInsteadOfCancelling() {
        SameNameRun run;
        const QByteArray s = run.base() + "/s";
        QVERIFY(run.put(s + "/x.txt", "X-new") && run.put(run.dst + "/x.txt", "X-old"));
        QVERIFY(run.put(s + "/pasta/in.txt", "IN-new") && run.put(run.dst + "/pasta/in.txt", "IN-old"));
        QVERIFY(run.put(s + "/y.txt", "Y-new"));
        run.sources = {s + "/x.txt", s + "/pasta", s + "/y.txt"};
        int lists = 0, singles = 0;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) {
            if(k == ExplorerConflictDialog::Kind::Multiple) return R::DecideEach;
            ++singles;
            return R::Skip;                              // in.txt: Ignorar
        };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>* out) {
            ++lists;
            if(lists <= 2) {                             // x.txt (the only file that can be listed), then the folder "pasta" itself: merge it
                for(const auto& it : items) out->append({it.key, R::Replace});
                return ExplorerConflictDialog::ListOutcome::Continue;
            }
            return ExplorerConflictDialog::ListOutcome::Back;   // Esc on the one-row list of pasta/in.txt (not on the list: it is inside a merged folder)
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const bool done = run.run(false);
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        QCOMPARE(lists, 3);
        QCOMPARE(singles, 1);                            // the three-choice page of in.txt appeared
        QCOMPARE(SameNameRun::slurp(run.dst + "/x.txt"), QByteArray("X-new"));
        QCOMPARE(SameNameRun::slurp(run.dst + "/pasta/in.txt"), QByteArray("IN-old"));
        QCOMPARE(SameNameRun::slurp(run.dst + "/y.txt"), QByteArray("Y-new"));   // the operation went on after the answer
    }

    void closingTheWindowOrCancelOverwritesNothing() {
        for(const int how : {0, 1, 2}) {   // 0: close/Esc on the choice page, 1: Cancelar on the list, 2: the list never returns decisions
            EngineRun run;
            ExplorerConflictDialog::Script script;
            script.choicePage = [&](ExplorerConflictDialog::Kind) { return how == 0 ? R::Cancel : R::DecideEach; };
            script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>&, QVector<ExplorerConflictDialog::Decision>*) {
                return how == 1 ? ExplorerConflictDialog::ListOutcome::Cancel : ExplorerConflictDialog::ListOutcome::Continue;   // Continue with no decisions
            };
            ExplorerConflictDialog::setScriptForTesting(&script);
            const bool done = run.copy();
            ExplorerConflictDialog::setScriptForTesting(nullptr);
            QVERIFY(done);
            for(const QString& n : run.names) QCOMPARE(run.read(n), run.dstData(n));
            for(const QString& n : QDir(run.dst).entryList(QDir::Files)) QVERIFY2(!n.contains(QLatin1String("(2)")), qPrintable(n));
        }
    }
    void replaceAllAndSkipAllStillWorkFromTheFirstPage() {
        for(const bool replace : {true, false}) {
            EngineRun run;
            ExplorerConflictDialog::Script script;
            script.choicePage = [&](ExplorerConflictDialog::Kind) { return replace ? R::Replace : R::Skip; };
            ExplorerConflictDialog::setScriptForTesting(&script);
            const bool done = run.copy();
            ExplorerConflictDialog::setScriptForTesting(nullptr);
            QVERIFY(done);
            for(const QString& n : run.names) QCOMPARE(run.read(n), replace ? run.srcData(n) : run.dstData(n));
        }
    }
    void aSingleConflictUsesTheComparisonListWithOneRow() {
        EngineRun run;
        run.names = QStringList{QStringLiteral("a.dat")};
        int lists = 0;
        QVector<ExplorerConflictDialog::ConflictItem> seen;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) { return k == ExplorerConflictDialog::Kind::Single ? R::DecideEach : R::Cancel; };
        script.list = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>* out) {
            ++lists; seen = items;
            out->append({items.first().key, R::KeepBoth});   // both boxes: the old one stays, the new one is numbered
            return ExplorerConflictDialog::ListOutcome::Continue;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        QVERIFY(run.copy());
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QCOMPARE(lists, 1);
        QCOMPARE(seen.size(), 1);
        QCOMPARE(run.read(QStringLiteral("a.dat")), run.dstData(QStringLiteral("a.dat")));
        QCOMPARE(run.read(QStringLiteral("a (2).dat")), run.srcData(QStringLiteral("a.dat")));
    }

    // The REAL list (not the script) driven by keys, through the real engine: without an explicit mark nothing is ever overwritten.
    void engineNeverOverwritesFromTheRealListWithoutExplicitMarks_data() {
        QTest::addColumn<int>("how");
        QTest::newRow("Enter on the opening page (Cancelar)") << 0;
        QTest::newRow("Space on the opening page (Cancelar)") << 1;
        QTest::newRow("Tab to Continuar + Enter (nothing marked: skip all)") << 2;
        QTest::newRow("Tab,Tab,Tab,Enter") << 3;
        QTest::newRow("Shift+Tab to the list, arrows and Enter") << 4;
        QTest::newRow("Esc (back) then the three-choice page Ignorar") << 5;
    }
    void engineNeverOverwritesFromTheRealListWithoutExplicitMarks() {
        QFETCH(int, how);
        EngineRun run;
        int choicePages = 0;
        ExplorerConflictDialog::Script script;   // only the three-choice pages are scripted; the list is the real window
        script.choicePage = [&](ExplorerConflictDialog::Kind k) {
            ++choicePages;
            if(how == 5) return choicePages == 1 ? R::DecideEach : R::Skip;
            return k == ExplorerConflictDialog::Kind::Multiple ? R::DecideEach : R::Cancel;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        driveList([how](ExplorerConflictListDialog* d) {
            switch(how) {
            case 0: pressList(d, Qt::Key_Return); break;
            case 1: pressList(d, Qt::Key_Space); break;
            case 2: tabTo(d, "conflictContinue"); pressList(d, Qt::Key_Return); break;
            case 3: pressList(d, Qt::Key_Tab); pressList(d, Qt::Key_Tab); pressList(d, Qt::Key_Tab); pressList(d, Qt::Key_Return); break;
            case 4: pressList(d, Qt::Key_Backtab, Qt::ShiftModifier); pressList(d, Qt::Key_Backtab, Qt::ShiftModifier); pressList(d, Qt::Key_Down);
                    pressList(d, Qt::Key_Right); pressList(d, Qt::Key_Return); break;
            default: pressList(d, Qt::Key_Escape); break;
            }
            if(d->isVisible()) d->cancelButton()->click();   // the keys above left the list open (they marked and pressed nothing): give up the operation
        });
        const bool done = run.copy();
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        for(const QString& n : run.names) QCOMPARE(run.read(n), run.dstData(n));
        for(const QString& n : QDir(run.dst).entryList(QDir::Files)) QVERIFY2(!n.contains(QLatin1String("(2)")), qPrintable(n));
    }
    void engineReplacesFromTheRealListOnlyAfterAnExplicitMarkAndContinuar() {
        EngineRun run;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) { return k == ExplorerConflictDialog::Kind::Multiple ? R::DecideEach : R::Cancel; };
        ExplorerConflictDialog::setScriptForTesting(&script);
        driveList([](ExplorerConflictListDialog* d) {
            // header of the source column ticked with Space (explicit), then Continuar with Enter: every file is replaced
            tabTo(d, "conflictSourceAll");
            pressList(d, Qt::Key_Space);
            tabTo(d, "conflictContinue");
            pressList(d, Qt::Key_Return);
        });
        const bool done = run.copy();
        ExplorerConflictDialog::setScriptForTesting(nullptr);
        QVERIFY(done);
        for(const QString& n : run.names) QCOMPARE(run.read(n), run.srcData(n));
    }

    // ---- delete / recycle (item 2): the same window, "Reciclando"/"Excluindo N itens de <pasta>", the graph counts items/s ----
    void deleteAndRecycleUseTheMeasuredWordingAndItemsPerSecond() {
        QCOMPARE(ExplorerTransferFormat::itemsSpeedLabel(123.4), QStringLiteral("Velocidade: 123 itens/s"));
        QCOMPARE(ExplorerTransferFormat::itemsSpeedLabel(1234), QStringLiteral("Velocidade: 1.234 itens/s"));
        QCOMPARE(ExplorerTransferFormat::itemsSpeedLabel(1), QStringLiteral("Velocidade: 1 item/s"));
        QTemporaryDir root;
        QDir().mkpath(root.filePath(QStringLiteral("bin1")));
        QFile f(root.filePath(QStringLiteral("bin1/d00001.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        const Fm::FilePathList list{Fm::FilePath::fromLocalPath(f.fileName().toLocal8Bit().constData())};
        for(const auto type : {Fm::FileOperation::Trash, Fm::FileOperation::Delete}) {
            const bool trash = type == Fm::FileOperation::Trash;
            Fm::FileOperation op(type, list);
            std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
            QVERIFY(d);
            d->setSourceFiles(list);
            // before the items are known: "Preparando-se para reciclar/excluir de bin1"
            QCOMPARE(QTextDocumentFragment_plain(d->findChild<QLabel*>(QStringLiteral("transferSummary"))->text()),
                     trash ? QStringLiteral("Preparando-se para reciclar de bin1") : QStringLiteral("Preparando-se para excluir de bin1"));
            qint64 now = 0;
            d->setClockForTesting([&now] { return now; });
            d->setFilesProcessed(0, 20000);
            QCOMPARE(QTextDocumentFragment_plain(d->findChild<QLabel*>(QStringLiteral("transferSummary"))->text()),
                     trash ? QStringLiteral("Reciclando 20.000 itens de bin1") : QStringLiteral("Excluindo 20.000 itens de bin1"));
            QVERIFY(d->speedGraph()->itemsMode());
            now = 1000; d->setFilesProcessed(100, 20000);
            now = 2000; d->setFilesProcessed(195, 20000);
            QVERIFY(d->speedSamples().size() >= 1);
            QCOMPARE(d->speedSamples().last().bytesPerSecond, 95.0);       // the "bytes" of the series are ITEMS here
            d->speedGraph()->setCurrentSpeed(95);
            QCOMPARE(d->speedGraph()->speedText(), QStringLiteral("Velocidade: 95 itens/s"));
            QCOMPARE(d->findChild<QLabel*>(QStringLiteral("transferDetailItems"))->text(), QStringLiteral("Itens restantes: 19.805"));
        }
    }
    void capturesStatesWhenArtifactsRequested() {
        const QString artifacts = qEnvironmentVariable("EXPLORER_TEST_ARTIFACTS");
        if(artifacts.isEmpty()) return;
        const QString dir = QDir(artifacts).filePath(QStringLiteral("transfer-dialog-w5"));
        QVERIFY(QDir().mkpath(dir));
        using S = ExplorerTransferController::State;
        constexpr std::uint64_t total = std::uint64_t(2684354560ULL);
        for(const bool dark : {true, false}) {
            const QString th = dark ? QStringLiteral("dark") : QStringLiteral("light");
            const auto save = [&](QWidget* w, const QString& name) {
                QVERIFY(QTest::qWaitForWindowExposed(w));
                QCoreApplication::processEvents();
                QVERIFY2(w->grab().toImage().save(QDir(dir).filePath(th + QLatin1Char('-') + name + QStringLiteral(".png"))), qPrintable(name));
            };
            const auto feed = [&](DialogFixture& fx, int pct) {
                qint64 now = 0;
                fx.dialog->setClockForTesting([&now] { return now; });
                fx.dialog->setDataTransferred(0, total);
                // 1.6 GB/s cache burst, a dip, then a slow climb (shape of the measured run)
                static const double mbps[] = {380, 260, 120, 60, 22, 24, 26, 28, 33, 40, 48, 56, 64, 76, 90, 104, 118, 140, 168, 205, 216, 224, 230, 218, 212, 216};
                double done = 0;
                for(const double v : mbps) {
                    now += 1000; done += v * MiB;
                    if(done >= total * pct / 100.0) break;
                    fx.dialog->setDataTransferred(std::uint64_t(done), total);
                }
                fx.dialog->setPercent(pct);
            };
            {   // compact, running 64 %
                DialogFixture fx; fx.dialog->setPauseAvailable(true); fx.dialog->setDarkTheme(dark);
                fx.dialog->setFilesProcessed(0, 1); fx.dialog->show(); feed(fx, 64);
                save(fx.dialog.get(), QStringLiteral("compact-running-64"));
            }
            {   // expanded, running 82 %
                DialogFixture fx; fx.dialog->setPauseAvailable(true); fx.dialog->setDarkTheme(dark);
                fx.dialog->show(); fx.dialog->setDetailsExpanded(true, false); feed(fx, 82);
                fx.dialog->setRemainingTime(5);
                fx.dialog->setFilesProcessed(0, 1);
                save(fx.dialog.get(), QStringLiteral("expanded-running-82"));
                fx.dialog->applyTransferState(S::Pausing, false);
                save(fx.dialog.get(), QStringLiteral("expanded-pausing-82"));
                fx.dialog->applyTransferState(S::Paused, true);
                save(fx.dialog.get(), QStringLiteral("expanded-paused-82"));
                fx.dialog->applyTransferState(S::Running, false);
                fx.dialog->applyTransferState(S::Cancelling, false);
                save(fx.dialog.get(), QStringLiteral("expanded-cancelling-82"));
            }
            {   // many files
                DialogFixture fx; fx.dialog->setPauseAvailable(true); fx.dialog->setDarkTheme(dark);
                fx.dialog->setFilesProcessed(0, 4021); fx.dialog->show(); fx.dialog->setDetailsExpanded(true, false);
                feed(fx, 36); fx.dialog->setRemainingTime(75);
                save(fx.dialog.get(), QStringLiteral("expanded-many-files-36"));
            }
            qputenv("EXPLORER_TRANSFER_THEME", dark ? "dark" : "light");
            {
                ExplorerConflictDialog::FileFacts s{QStringLiteral("grande-2g5.bin"), QStringLiteral("src"), 2684354560ULL, QDateTime(QDate(2026, 11, 25), QTime(11, 14))};
                ExplorerConflictDialog::FileFacts d{QStringLiteral("grande-2g5.bin"), QStringLiteral("dst1"), 2684354560ULL, QDateTime(QDate(2026, 11, 25), QTime(11, 14))};
                const QString link = QStringLiteral("<a href=\"#\" style=\"color:%1;text-decoration:none\">%2</a>");
                const QString col = ExplorerDialogTheme::of(dark).link.name();
                std::unique_ptr<ExplorerConflictDialog> one(ExplorerConflictDialog::single(
                    QStringLiteral("Copiando 1 item de %1 para %2").arg(link.arg(col, QStringLiteral("src")), link.arg(col, QStringLiteral("dst1"))), s, d));
                one->show(); save(one.get(), QStringLiteral("conflict-single"));
                std::unique_ptr<ExplorerConflictDialog> many(ExplorerConflictDialog::multiple(
                    QStringLiteral("Copiando 40 itens de %1 para %2").arg(link.arg(col, QStringLiteral("small")), link.arg(col, QStringLiteral("dst1"))), 40));
                many->show(); save(many.get(), QStringLiteral("conflict-multiple"));
                ExplorerConflictDialog::FileFacts f{QStringLiteral("bloqueado.txt"), QString(), 100000, QDateTime(QDate(2026, 11, 25), QTime(11, 36))};
                std::unique_ptr<ExplorerConflictDialog> err(ExplorerConflictDialog::error(QStringLiteral("Arquivo em Uso"),
                    QStringLiteral("A ação não pode ser concluída porque o arquivo está aberto em outro programa.\nFeche o arquivo e tente novamente."), f));
                err->show(); save(err.get(), QStringLiteral("error-in-use"));
                // the comparison list (the 12 files of the VM capture)
                auto list = listDialog(vmFixture());
                save(list.get(), QStringLiteral("conflict-list-initial"));
                list->setKeep(2, true, false); list->setKeep(3, false, true); list->setKeep(4, true, true);
                save(list.get(), QStringLiteral("conflict-list-selected"));
                list->setIgnoreIdentical(true);
                save(list.get(), QStringLiteral("conflict-list-ignoring-identical"));
                list->scrollTo(10000);
                save(list.get(), QStringLiteral("conflict-list-end"));
                auto oneRow = listDialog({vmFixture().first()});
                save(oneRow.get(), QStringLiteral("conflict-list-one"));
            }
            {   // recycle (items per second)
                QTemporaryDir root;
                QDir().mkpath(root.filePath(QStringLiteral("bin1")));
                QFile f(root.filePath(QStringLiteral("bin1/d00001.txt")));
                QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
                const Fm::FilePathList list{Fm::FilePath::fromLocalPath(f.fileName().toLocal8Bit().constData())};
                Fm::FileOperation op(Fm::FileOperation::Trash, list);
                std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
                d->setDarkTheme(dark);
                d->setSourceFiles(list);
                d->show();
                save(d.get(), QStringLiteral("recycle-preparing"));
                qint64 now = 0;
                d->setClockForTesting([&now] { return now; });
                d->setFilesProcessed(0, 20000);
                static const double ips[] = {123, 110, 104, 99, 97, 96, 96, 97, 98, 96, 95, 93, 92, 90};
                std::uint64_t done = 0;
                for(const double v : ips) { now += 1000; done += std::uint64_t(v); d->setFilesProcessed(done, 20000); }
                d->setPercent(int(done * 100 / 20000));
                d->setCurFile(QStringLiteral("d04897.txt"));
                d->setDetailsExpanded(true, false);
                d->setRemainingTime(135);
                save(d.get(), QStringLiteral("recycle-expanded"));
            }
            qputenv("EXPLORER_TRANSFER_THEME", "dark");
        }
    }

private:
    static QString QTextDocumentFragment_plain(const QString& html) {
        QString out;
        bool inTag = false;
        for(const QChar c : html) { if(c == QLatin1Char('<')) inTag = true; else if(c == QLatin1Char('>')) inTag = false; else if(!inTag) out += c; }
        return out;
    }

    void graphGeometry(bool dark) {
        const auto c = ExplorerSpeedGraph::colors(dark, ExplorerSpeedGraph::State::Running);
        // 50 % progress, a rising series that stays below the line of the label rows used below
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(dark, ExplorerSpeedGraph::State::Running, 0.5, ramp(10, 0.5, 20 * MiB, 80 * MiB)));
        g->setCurrentSpeed(80 * MiB);
        const QImage img = render(g.get());
        const double dpr = g->devicePixelRatioF();
        const int t = std::max(1, int(std::floor(dpr)));
        const int x0 = 2 * t, plotW = img.width() - 4 * t;
        const int edge = x0 + int(std::lround(0.5 * plotW));
        const auto near1 = [&](int got, int want, const char* what) { QVERIFY2(qAbs(got - want) <= 1, what); };
        // tint ends at the progress; beyond it the background
        int lastTint = -1;
        const int rowY = dev(g.get(), 4);                           // top rows: above the curve, above the grid rows
        for(int x = x0; x < img.width() - 2 * t; ++x) if(px(img, x, rowY) == c.tint || px(img, x, rowY) == c.gridIn) lastTint = x;
        near1(lastTint + 1, edge, "progress edge");
        QCOMPARE(px(img, edge + dev(g.get(), 10), rowY), c.background);
        // 9 vertical grid lines at 1 + 39.2 k (graph-local, 96 dpi)
        for(int k = 1; k <= 9; ++k) {
            const int x = dev(g.get(), 1 + 39.2 * k);
            const QColor want = x < edge ? c.gridIn : c.gridOut;
            QCOMPARE(px(img, x, rowY), want);
        }
        // 4 horizontal grid rows (17, 32, 48, 63), split at the edge
        const int speedRow = lineRow(img, c.line);
        QVERIFY(speedRow > 0);
        for(const int row : {17, 32, 48, 63}) {
            if(qAbs(dev(g.get(), row) - speedRow) < t) continue;      // the speed line covers this grid row
            QCOMPARE(px(img, edge + dev(g.get(), 20), dev(g.get(), row)), c.gridOut);
        }
        // ring and border
        QCOMPARE(px(img, 0, img.height() / 2), c.border);
        QCOMPARE(px(img, t, rowY), c.ring);
        // curve: fill colour at the bottom of the plot under the progress, nothing beyond it
        const int bottomRow = img.height() - 2 * t - 1;
        QCOMPARE(px(img, x0 + 3, bottomRow), c.fill);
        QVERIFY(px(img, edge + dev(g.get(), 15), bottomRow) != c.fill);
        // the label ink uses the line colour
        QVERIFY(countColour(img, c.line, QRect(img.width() / 2, 0, img.width() / 2, img.height())) > 20);
    }
};

int main(int argc, char** argv) {
    // The test never touches the real profile: the persisted "Menos/Mais detalhes" goes to a temporary file.
    QTemporaryDir confDir;
    qputenv("EXPLORER_TRANSFER_DIALOG_CONF", confDir.filePath(QStringLiteral("transfer-dialog.conf")).toLocal8Bit());
    qputenv("EXPLORER_TRANSFER_THEME", "dark");
    qputenv("EXPLORER_TRANSFER_ANIMATION", "0");
    qunsetenv("LANGUAGE");
    qputenv("LC_ALL", "pt_BR.UTF-8");
    QApplication app(argc, argv);
    TransferDialogTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_transferdlg.moc"
