// SPDX-License-Identifier: GPL-2.0-or-later
// Integration of wave 13: w13-del and w13-ren each wrote an explorersafetext.{h,cpp}. Unified: PCManFM::explorerSafeText (delete / Recycle Bin boxes,
// copy dialog) and ExplorerSafeText::safeName (rename / chooser / network errors) are the same function, defined once.
#include "application.h"
#include "explorerfileprompts.h"
#include "explorermessagebox.h"
#include "explorerrenameprompts.h"
#include "explorersafetext.h"

#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractButton>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using namespace PCManFM;
namespace R = ExplorerRename;
using FP = ExplorerFilePrompts;

namespace {
QStringList snapshot(const QString& dir) {
    QStringList out;
    QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) {
        const QString path = it.next();
        const QFileInfo fi(path);
        const QString rel = path.mid(dir.size());
        if(fi.isSymLink()) out << rel + QStringLiteral(" -> ") + fi.symLinkTarget();
        else if(fi.isDir()) out << rel + QLatin1Char('/');
        else { QFile f(path); f.open(QIODevice::ReadOnly); out << rel + QLatin1Char('=') + QString::fromUtf8(f.readAll()); }
    }
    out.sort();
    return out;
}
void writeFile(const QString& path, const QByteArray& data) { QFile f(path); QVERIFY2(f.open(QIODevice::WriteOnly), qPrintable(path)); f.write(data); }
bool hasBidiOrControl(const QString& s) {
    for(const QChar c : s) if((c.category() == QChar::Other_Format || c.category() == QChar::Other_Control) && c.unicode() != 0x200C && c.unicode() != 0x200D && c.unicode() != 0x200B && c != QLatin1Char('\n')) return true;   // (the box wraps with \n and puts a ZWSP in long words)
    return false;
}
const QString kHostile = QStringLiteral("gpj\u202Etxt.exe\u2066x\nz");
}  // namespace

class W13IntTest : public QObject {
    Q_OBJECT
    // Answers the next visible box with `buttonId` after copying what it shows.
    QString title, text; QStringList data; bool seen = false;
    void answerNext(int buttonId) {
        QTimer::singleShot(15, this, [this, buttonId] {
            ExplorerMessageBox* b = nullptr;
            for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<ExplorerMessageBox*>(t)) if(m->isVisible()) b = m;
            if(!b) { answerNext(buttonId); return; }
            QTest::qWait(60);
            seen = true; title = b->spec().title; text = b->spec().text; data = b->spec().dataLines;
            if(auto* btn = b->button(buttonId)) btn->click(); else b->reject();
        });
    }
private Q_SLOTS:
    // Both spellings are ONE rule: control / line break / bidi -> U+FFFD, ZWJ / ZWNJ stay, plain names pass through.
    void bothApisAreTheSameFunction() {
        const QStringList samples = {kHostile, QStringLiteral("normal.txt"), QStringLiteral("a\u200db\u200cc"), QStringLiteral("\u061cx\u200ey\u200f"),
                                     QStringLiteral("\u2028\u2029\t\x01"), QString(), QStringLiteral("<b>x</b>.txt")};
        for(const QString& s : samples) {
            QCOMPARE(ExplorerSafeText::safeName(s), explorerSafeText(s));
            QVERIFY2(!hasBidiOrControl(explorerSafeText(s)), qPrintable(s));
        }
        QCOMPARE(explorerSafeText(QStringLiteral("a\u200db")), QStringLiteral("a\u200db"));
        QCOMPARE(explorerSafeText(QStringLiteral("a\u202eb")), QStringLiteral("a\uFFFDb"));
        QCOMPARE(explorerSafeText(QStringLiteral("<b>x</b>.txt")), QStringLiteral("<b>x</b>.txt"));   // text, not markup: PlainText is the label's job
    }
    // The rule is defined exactly once in the sources (explorersafetext.cpp): no second copy of the ZWJ / ZWNJ exemption + category test.
    void theRuleIsDefinedOnce() {
        QDirIterator it(QStringLiteral(W13INT_SOURCE_DIR), {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files);
        QStringList definers;
        int files = 0;
        while(it.hasNext()) {
            const QString path = it.next();
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadOnly));
            ++files;
            if(f.readAll().contains("0x200D")) definers << QFileInfo(path).fileName();
        }
        QVERIFY(files > 100);
        QCOMPARE(definers, QStringList{QStringLiteral("explorersafetext.cpp")});
    }
    // A1 (w13-ren) with M4 (w13-del): a link to a folder renamed onto a folder whose name carries bidi controls never merges, the "name taken" box
    // shows the sanitised name (the unified function), and the content of both folders is intact.
    void aLinkOverAFolderAsksTheTakenNameBoxWithTheUnifiedSafeName() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString hostileDir = QStringLiteral("ex\u202Eist\u2066ente");
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("dir")));
        writeFile(d.filePath(QStringLiteral("dir/a.txt")), "A");
        QVERIFY(QFile::link(QStringLiteral("dir"), d.filePath(QStringLiteral("lnk"))));
        QVERIFY(QDir(d.path()).mkdir(hostileDir));
        writeFile(d.filePath(hostileDir + QStringLiteral("/dono.txt")), "dono");
        const QStringList before = snapshot(d.path());
        const Fm::FilePath base = Fm::FilePath::fromLocalPath(d.path().toUtf8().constData());
        seen = false;
        answerNext(QMessageBox::No);
        // isDir = true: libfm follows the link, it says "folder" for a link to a folder
        const auto res = R::commitRename(nullptr, base.child("lnk"), true, QStringLiteral("lnk"), hostileDir, nullptr);
        QVERIFY(seen);
        QCOMPARE(res, R::CommitResult::Cancelled);                               // No: the old name (owner)
        QCOMPARE(title, QStringLiteral("Renomear Arquivo"));                     // not "Confirmar substituição de pasta"
        QVERIFY2(!hasBidiOrControl(text) && text.contains(explorerSafeText(hostileDir)), qPrintable(text));
        QCOMPARE(snapshot(d.path()), before);                                    // No: nothing moved; both folders and the link are as they were
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("lnk"))).isSymLink());
    }
    // The delete box (w13-del) names an item through the same function: no bidi / control reaches its lines.
    void theDeleteBoxNamesAnItemThroughTheSameFunction() {
        FP::Facts f;
        f.valid = true; f.name = kHostile; f.size = 10; f.modified = 1700000000; f.created = 1690000000; f.originalPath = QStringLiteral("/home/u/") + kHostile;
        for(FP::Kind k : {FP::Kind::MoveToTrash, FP::Kind::DeletePermanently}) {
            const FP::Plan p = FP::plan(k, 1, f);
            QVERIFY(!p.dataLines.isEmpty());
            for(const QString& l : p.dataLines) QVERIFY2(!hasBidiOrControl(l), qPrintable(l));
            QVERIFY(p.dataLines.join(QLatin1Char('|')).contains(explorerSafeText(kHostile)));
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("w13int-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    W13IntTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_w13int.moc"
