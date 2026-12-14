// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Gerenciador de arquivos padrão" (docs/fidelity/default-file-manager.md): the module that sets ExplorerQt as the application folders open with and
// puts the previous one back, and the box on Preferences > Outros aplicativos. EVERYTHING runs in a private tree: main() points HOME and every XDG
// variable at it BEFORE the first GLib call, the "system" applications are fake .desktop files (their Exec is a script that only writes a marker,
// and it is never started), and the test refuses to run when GLib's configuration directory is not inside that tree (the real mimeapps.list is
// never read or written).
//   DEFAULTFM_SHOTS=<dir>  writes a capture of the box in each state.
#include "application.h"
#include "explorerappicons.h"
#include "explorerdefaultfm.h"
#include "explorerdefaultfmbox.h"
#include "explorermessagebox.h"
#include "explorerportalpage.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QCryptographicHash>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QtTest>

#include <gio/gio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <functional>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace Dfm = ExplorerDefaultFm;

namespace {

QString g_root;   // the private tree: <root>/h is HOME, <root>/sys holds the "system" applications

QString P(const QString& rel) { return g_root + u'/' + rel; }
QByteArray readAll(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
bool writeAll(const QString& path, const QByteArray& data, QFileDevice::Permissions perms = {}) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(data);
    f.close();
    if(perms) f.setPermissions(perms);
    return true;
}

// path -> "d:<mode>" | "f:<sha256>:<mode>" | "l:<target>" for everything below the tree (links are not followed)
QMap<QString, QString> snapshot() {
    QMap<QString, QString> out;
    QDirIterator it(g_root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString rel = fi.filePath().mid(g_root.size() + 1);
        if(fi.isSymLink()) out.insert(rel, u"l:"_s + fi.symLinkTarget());
        else if(fi.isDir()) out.insert(rel, u"d:"_s + QString::number(int(fi.permissions()), 16));
        else out.insert(rel, u"f:"_s + QString::fromLatin1(QCryptographicHash::hash(readAll(fi.filePath()), QCryptographicHash::Sha256).toHex()) + u":"_s + QString::number(int(fi.permissions()), 16));
    }
    return out;
}
QString diffOf(const QMap<QString, QString>& a, const QMap<QString, QString>& b) {
    QStringList out;
    for(auto it = b.cbegin(); it != b.cend(); ++it) if(a.value(it.key()) != it.value()) out << (a.contains(it.key()) ? u"changed "_s : u"added   "_s) + it.key();
    for(auto it = a.cbegin(); it != a.cend(); ++it) if(!b.contains(it.key())) out << u"removed "_s + it.key();
    return out.join(u'\n');
}

Dfm::Environment env() {
    Dfm::Environment e;
    e.mimeappsPath = P(u"h/.config/mimeapps.list"_s);
    e.stateDir = P(u"h/.local/state/explorerqt"_s);
    e.appId = u"explorerqt.desktop"_s;
    return e;
}
QString recordPath() { return env().stateDir + u"/default-fm-backup.json"_s; }
QString mimeapps() { return env().mimeappsPath; }

void desktop(const QString& path, const QString& name, const QString& exec, bool folders) {
    QByteArray text = "[Desktop Entry]\nType=Application\nName=" + name.toUtf8() + "\nExec=" + exec.toUtf8() + " %U\n";
    if(folders) text += "MimeType=inode/directory;\n";
    QVERIFY2(writeAll(path, text), qPrintable(path));
}

const QByteArray kPlain =
    "# kept exactly as it is, comment included\n"
    "[Added Associations]\n"
    "text/plain=fakeedit.desktop;\n"
    "\n"
    "[Default Applications]\n"
    "text/plain=fakeedit.desktop\n"
    "image/png=viewer.desktop\n";
const QByteArray kWithPrior =
    "# kept exactly as it is, comment included\n"
    "[Added Associations]\n"
    "inode/directory=fakefm.desktop;otherfm.desktop;\n"
    "text/plain=fakeedit.desktop;\n"
    "\n"
    "[Default Applications]\n"
    "text/plain=fakeedit.desktop\n"
    "inode/directory=fakefm.desktop\n";

struct BoxSeen {
    bool seen = false;
    QString title, text, info, buttons, defaultButton, objectName;
};

struct RestorePerms {   // a read-only fixture must be writable again for the next slot and for the cleanup of the tree
    QString path;
    QFileDevice::Permissions perms;
    ~RestorePerms() { QFile::setPermissions(path, perms); }
};

}  // namespace

class DefaultFmTest : public QObject {
    Q_OBJECT

    QString shotDir_;
    QPalette oldPalette_;
    QPointer<PreferencesDialog> dialog_;
    int shots_ = 0;

    QString eff() { return Dfm::status(env()).current.id; }
    void settle(const QString& id) { QTRY_COMPARE_WITH_TIMEOUT(eff(), id, 5000); }
    // GLib answers from a cache that its own file monitors refresh: after a write of the test, wait until it says what the file says
    void put(const QByteArray& bytes, const QString& expectedDefault) {
        QVERIFY(writeAll(mimeapps(), bytes));
        settle(expectedDefault);
    }
    QByteArray current() { return readAll(mimeapps()); }
    bool hasRecord() { return QFileInfo::exists(recordPath()); }
    static QString value(const QByteArray& file, const char* group, const char* key, bool* found = nullptr) {
        return Dfm::MimeappsText::value(file, QString::fromLatin1(group), QString::fromLatin1(key), found);
    }

    // Runs `action` (which ends in a modal ExplorerMessageBox); the poller reads the box after its first 150 ms and presses `answer` (a button text,
    // without &; none matching: rejects it).
    BoxSeen withBox(const std::function<void()>& action, const QString& answer) {
        BoxSeen seen;
        QElapsedTimer sinceSeen;
        QTimer poll;
        poll.setInterval(25);
        connect(&poll, &QTimer::timeout, &poll, [&] {
            auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
            if(!box || seen.seen) return;
            if(!sinceSeen.isValid()) { sinceSeen.start(); return; }
            if(sinceSeen.elapsed() < 150) return;
            seen.seen = true;
            seen.title = box->windowTitle();
            seen.objectName = box->objectName();
            for(auto* l : box->findChildren<QLabel*>()) {
                if(l->objectName() == u"explorerMsgText"_s) seen.text = l->text();
                if(l->objectName() == u"explorerMsgInformative"_s) seen.info = l->text();
            }
            QAbstractButton* target = nullptr;
            for(auto* b : box->findChildren<QAbstractButton*>()) {
                QString t = b->text(); t.remove(u'&');
                seen.buttons += t + u"|"_s;
                if(t == answer) target = b;
            }
            if(auto* f = qobject_cast<QAbstractButton*>(box->focusWidget())) { seen.defaultButton = f->text(); seen.defaultButton.remove(u'&'); }
            if(target) target->click(); else box->reject();
        });
        QTimer watchdog;
        watchdog.setSingleShot(true);
        connect(&watchdog, &QTimer::timeout, &watchdog, [] { if(QWidget* m = QApplication::activeModalWidget()) m->close(); });
        poll.start();
        watchdog.start(8000);
        action();
        return seen;
    }
    static QString label(QWidget* root, const char* name) { auto* l = root->findChild<QLabel*>(QString::fromLatin1(name)); return l ? l->text() : u"<missing %1>"_s.arg(QString::fromLatin1(name)); }
    static QPushButton* toggle(QWidget* root) { return root->findChild<QPushButton*>(u"defaultFmToggle"_s); }
    void shot(QWidget* w, const QString& name) { if(!shotDir_.isEmpty()) w->grab().save(shotDir_ + u"/"_s + name + u".png"_s); }

    // a box on its own, with the environment of the sandbox
    struct BoxHolder {
        std::unique_ptr<Dfm::Environment> e = std::make_unique<Dfm::Environment>(env());
        ExplorerDefaultFmBox* box;
        BoxHolder() {
            ExplorerDefaultFmBox::setEnvironmentForTesting(e.get());
            box = new ExplorerDefaultFmBox;
            box->resize(560, 320);
            box->show();
            QTest::qWaitForWindowExposed(box);
            QTest::qWait(80);
        }
        ~BoxHolder() { delete box; ExplorerDefaultFmBox::setEnvironmentForTesting(nullptr); }
    };

private Q_SLOTS:
    void initTestCase() {
        // the safety net of the whole file: GLib must be looking at the private tree
        QCOMPARE(QString::fromUtf8(g_get_user_config_dir()), P(u"h/.config"_s));
        QCOMPARE(QString::fromUtf8(g_get_user_data_dir()), P(u"h/.local/share"_s));
        QVERIFY(g_root.startsWith(u"/dev/shm/"_s) || g_root.startsWith(QDir::tempPath()));
        shotDir_ = qEnvironmentVariable("DEFAULTFM_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        qputenv("EXPLORER_DIALOG_CHROME", "translucent"); qputenv("EXPLORER_DIALOG_SHADOW", "0");
        qputenv("EXPLORER_MSGBOX_CHROME", "translucent"); qputenv("EXPLORER_MSGBOX_SHADOW", "0");
        oldPalette_ = QApplication::palette();
    }
    void init() {
        QFile::setPermissions(P(u"h/.config"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QDir cfg(P(u"h/.config"_s));
        for(const QString& n : cfg.entryList(QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) { QFile::setPermissions(cfg.filePath(n), QFile::ReadOwner | QFile::WriteOwner); QFile::remove(cfg.filePath(n)); }
        QDir(env().stateDir).removeRecursively();
        QFile::remove(P(u"marker"_s));
        // the launcher of ExplorerQt: its program is a script that would leave a marker if anybody ever ran it
        QVERIFY(writeAll(P(u"bin/fake-explorerqt"_s), "#!/bin/sh\ntouch " + P(u"marker"_s).toUtf8() + "\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        desktop(P(u"h/.local/share/applications/explorerqt.desktop"_s), u"Fake ExplorerQt"_s, P(u"bin/fake-explorerqt"_s), true);
        desktop(P(u"sys/applications/autofm.desktop"_s), u"Auto FM"_s, u"/bin/true"_s, true);          // the system's own choice for folders
        desktop(P(u"sys/applications/fakefm.desktop"_s), u"Fake FM"_s, u"/bin/true"_s, false);
        desktop(P(u"sys/applications/otherfm.desktop"_s), u"Other FM"_s, u"/bin/true"_s, false);
        QVERIFY(writeAll(P(u"sys/applications/mimeinfo.cache"_s), "[MIME Cache]\ninode/directory=autofm.desktop;\n"));
        QDir().mkpath(P(u"h/.local/state"_s));
        settle(u"autofm.desktop"_s);
    }
    void cleanup() {
        if(dialog_) dialog_->close();
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QDialog*>(w) && w->isVisible()) w->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        ExplorerDefaultFmBox::setEnvironmentForTesting(nullptr);
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
        QApplication::setPalette(oldPalette_);
        QVERIFY2(!QFileInfo::exists(P(u"marker"_s)), "a launcher was started");
    }

    // ---- the text helpers ------------------------------------------------------------------------------------------------------------------------
    void theLineHelpersChangeOnlyTheirLine() {
        const QByteArray file = kWithPrior;
        bool found = false;
        QCOMPARE(value(file, "Default Applications", "inode/directory", &found), u"fakefm.desktop"_s);
        QVERIFY(found);
        QCOMPARE(value(file, "Added Associations", "inode/directory"), u"fakefm.desktop;otherfm.desktop;"_s);
        value(file, "Removed Associations", "inode/directory", &found);
        QVERIFY(!found);
        QCOMPARE(Dfm::MimeappsText::ids(u"a.desktop; b.desktop;;"_s), QStringList({u"a.desktop"_s, u"b.desktop"_s}));
        // replace: the other lines stay byte for byte
        QByteArray changed = Dfm::MimeappsText::with(file, u"Default Applications"_s, u"inode/directory"_s, u"x.desktop"_s, false);
        QCOMPARE(changed, QByteArray(file).replace("inode/directory=fakefm.desktop\n", "inode/directory=x.desktop\n"));
        // remove
        changed = Dfm::MimeappsText::with(file, u"Default Applications"_s, u"inode/directory"_s, QString(), true);
        QCOMPARE(changed, QByteArray(file).replace("inode/directory=fakefm.desktop\n", ""));
        // add a key to an existing group goes after its last line (not after the blank line that separates the next group)
        changed = Dfm::MimeappsText::with(kPlain, u"Added Associations"_s, u"inode/directory"_s, u"x.desktop;"_s, false);
        QCOMPARE(changed, QByteArray(kPlain).replace("text/plain=fakeedit.desktop;\n\n[Default", "text/plain=fakeedit.desktop;\ninode/directory=x.desktop;\n\n[Default"));
        // a group that is not there is appended, whatever the file ends with
        changed = Dfm::MimeappsText::with(kPlain, u"Removed Associations"_s, u"a/b"_s, u"x.desktop;"_s, false);
        QCOMPARE(changed, kPlain + "\n[Removed Associations]\na/b=x.desktop;\n");
        changed = Dfm::MimeappsText::with("[Default Applications]\na/b=c.desktop", u"Default Applications"_s, u"d/e"_s, u"f.desktop"_s, false);
        QCOMPARE(changed, QByteArray("[Default Applications]\na/b=c.desktop\nd/e=f.desktop"));
        // the same key in another group is another key
        QCOMPARE(Dfm::MimeappsText::with("[A]\nk=1\n[B]\nk=2\n", u"B"_s, u"k"_s, QString(), true), QByteArray("[A]\nk=1\n[B]\n"));
    }

    // ---- no launcher: nothing can be set --------------------------------------------------------------------------------------------------------
    void aCopyWithoutALauncherCannotBeSetAsTheDefault() {
        QVERIFY(QFile::remove(P(u"h/.local/share/applications/explorerqt.desktop"_s)));
        QVERIFY(writeAll(mimeapps(), kPlain));
        QTRY_COMPARE(Dfm::status(env()).state, Dfm::State::NotInstalled);
        const Dfm::Status st = Dfm::status(env());
        QCOMPARE(st.problem, u"no-desktop-file"_s);
        QCOMPARE(st.detail, u"explorerqt.desktop"_s);
        const auto before = snapshot();
        const Dfm::Result r = Dfm::setAsDefault(env());
        QCOMPARE(r.outcome, Dfm::Outcome::Refused);
        QCOMPARE(r.code, u"not-installed"_s);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        QCOMPARE(Dfm::revert(env()).code, u"no-record"_s);
    }
    void aLauncherWhoseProgramIsGoneCannotBeSetEither() {
        desktop(P(u"h/.local/share/applications/explorerqt.desktop"_s), u"Fake ExplorerQt"_s, P(u"bin/does-not-exist"_s), true);
        // GLib may refuse to build the entry at all (TryExec) or we find the program missing: either way nothing is set
        QTRY_VERIFY(Dfm::status(env()).state == Dfm::State::NotInstalled);
        const auto before = snapshot();
        QCOMPARE(Dfm::setAsDefault(env()).outcome, Dfm::Outcome::Refused);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        const Dfm::Status st = Dfm::status(env());
        QCOMPARE(st.problem, u"exec-missing"_s);
        QVERIFY(st.detail.endsWith(u"does-not-exist"_s));
    }

    // ---- the round trip ------------------------------------------------------------------------------------------------------------------------
    void theAnswerIsFreshRightAfterOurOwnChange() {
        QVERIFY(writeAll(mimeapps(), kWithPrior));
        settle(u"fakefm.desktop"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        QCOMPARE(eff(), u"explorerqt.desktop"_s);   // no waiting: the box reads it right after the action
        QCOMPARE(Dfm::status(env()).state, Dfm::State::DefaultSetHere);
        QVERIFY(Dfm::revert(env()).ok());
        QCOMPARE(eff(), u"fakefm.desktop"_s);
        QCOMPARE(Dfm::status(env()).state, Dfm::State::NotDefault);
    }
    void settingWithoutAnEntryAndRevertingRemovesWhatWasCreated() {
        QVERIFY(writeAll(mimeapps(), kPlain));
        settle(u"autofm.desktop"_s);
        const auto before = snapshot();
        const Dfm::Result set = Dfm::setAsDefault(env());
        QCOMPARE(set.code, u"set"_s);
        QVERIFY(set.ok());
        settle(u"explorerqt.desktop"_s);
        const Dfm::Status st = Dfm::status(env());
        QCOMPARE(st.state, Dfm::State::DefaultSetHere);
        QCOMPARE(st.previous.id, u"autofm.desktop"_s);
        QCOMPARE(st.previous.name, u"Auto FM"_s);
        QVERIFY(!st.previousExplicit);   // there was no entry: the system chose
        QCOMPARE(value(current(), "Default Applications", "inode/directory"), u"explorerqt.desktop"_s);
        QVERIFY(hasRecord());
        // everything that changed is under ~/.config or ~/.local
        const auto during = snapshot();
        for(auto it = during.cbegin(); it != during.cend(); ++it)
            if(before.value(it.key()) != it.value()) QVERIFY2(it.key().startsWith(u"h/.config"_s) || it.key().startsWith(u"h/.local"_s), qPrintable(it.key()));
        // the record is private
        QCOMPARE(QFileInfo(recordPath()).permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther), QFileDevice::Permissions());

        const Dfm::Result back = Dfm::revert(env());
        QCOMPARE(back.code, u"reverted"_s);
        QVERIFY(back.notRestored.isEmpty());
        QCOMPARE(current(), kPlain);   // byte for byte
        QVERIFY(!hasRecord());
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        settle(u"autofm.desktop"_s);
        QCOMPARE(Dfm::status(env()).state, Dfm::State::NotDefault);
    }
    void withoutAMimeappsListAtAllTheFileIsRemovedAgain() {
        QVERIFY(!QFileInfo::exists(mimeapps()));
        const auto before = snapshot();
        QVERIFY(Dfm::setAsDefault(env()).ok());
        QVERIFY(QFileInfo::exists(mimeapps()));
        settle(u"explorerqt.desktop"_s);
        QVERIFY(Dfm::revert(env()).ok());
        QVERIFY(!QFileInfo::exists(mimeapps()));
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        settle(u"autofm.desktop"_s);
    }
    void anExplicitEntryComesBackExactly() {
        put(kWithPrior, u"fakefm.desktop"_s);
        const auto before = snapshot();
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        const Dfm::Status st = Dfm::status(env());
        QCOMPARE(st.state, Dfm::State::DefaultSetHere);
        QCOMPARE(st.previous.id, u"fakefm.desktop"_s);
        QCOMPARE(st.previous.name, u"Fake FM"_s);
        QVERIFY(st.previousExplicit);
        QVERIFY(current() != kWithPrior);
        QVERIFY(Dfm::revert(env()).ok());
        QCOMPARE(current(), kWithPrior);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        settle(u"fakefm.desktop"_s);
    }
    void twoRoundTripsLeaveNoResidue() {
        put(kWithPrior, u"fakefm.desktop"_s);
        const auto before = snapshot();
        for(int i = 0; i < 2; ++i) {
            QVERIFY(Dfm::setAsDefault(env()).ok());
            settle(u"explorerqt.desktop"_s);
            QVERIFY(Dfm::revert(env()).ok());
            settle(u"fakefm.desktop"_s);
            QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        }
    }

    // ---- the file changed after us -----------------------------------------------------------------------------------------------------------
    void aFileEditedAfterwardsKeepsTheEditAndLosesOnlyOurLines_data() {
        QTest::addColumn<QByteArray>("original");
        QTest::addColumn<QString>("previousDefault");
        QTest::newRow("no entry before") << kPlain << u"autofm.desktop"_s;
        QTest::newRow("explicit entry before") << kWithPrior << u"fakefm.desktop"_s;
    }
    void aFileEditedAfterwardsKeepsTheEditAndLosesOnlyOurLines() {
        QFETCH(QByteArray, original);
        QFETCH(QString, previousDefault);
        put(original, previousDefault);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        // another program adds its own line and a comment: the file is no longer what we wrote
        QByteArray edited = Dfm::MimeappsText::with(current(), u"Default Applications"_s, u"image/jpeg"_s, u"viewer.desktop"_s, false);
        edited += "# added by somebody else\n";
        put(edited, u"explorerqt.desktop"_s);
        const Dfm::Result r = Dfm::revert(env());
        QCOMPARE(r.code, u"reverted"_s);
        const QByteArray after = current();
        QCOMPARE(value(after, "Default Applications", "image/jpeg"), u"viewer.desktop"_s);   // the edit of the other program stays
        QVERIFY(after.contains("# added by somebody else"));
        QCOMPARE(value(after, "Default Applications", "text/plain"), u"fakeedit.desktop"_s);
        bool found = false;
        const QString def = value(after, "Default Applications", "inode/directory", &found);
        const QString added = value(after, "Added Associations", "inode/directory");
        if(original == kWithPrior) {
            QVERIFY(found);
            QCOMPARE(def, u"fakefm.desktop"_s);
            QCOMPARE(added, u"fakefm.desktop;otherfm.desktop;"_s);
        } else {
            QVERIFY2(!found, "the entry we created must be REMOVED, not replaced by the application that was current");
            bool addedFound = true;
            value(after, "Added Associations", "inode/directory", &addedFound);
            QVERIFY(!addedFound);
        }
        QVERIFY(!hasRecord());
        settle(previousDefault);
    }
    void aRecordWithoutTheAfterHashStillReverts() {   // a crash between the system call and the second write of the record
        put(kWithPrior, u"fakefm.desktop"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        QJsonObject o = QJsonDocument::fromJson(readAll(recordPath())).object();
        QVERIFY(!o.value(u"sha256After"_s).toString().isEmpty());
        o.insert(u"sha256After"_s, QString());
        QVERIFY(writeAll(recordPath(), QJsonDocument(o).toJson(), QFile::ReadOwner | QFile::WriteOwner));
        QVERIFY(Dfm::revert(env()).ok());
        const QByteArray after = current();
        QCOMPARE(value(after, "Default Applications", "inode/directory"), u"fakefm.desktop"_s);
        QCOMPARE(value(after, "Added Associations", "inode/directory"), u"fakefm.desktop;otherfm.desktop;"_s);
        settle(u"fakefm.desktop"_s);
    }
    void aPreviousApplicationThatIsGoneIsNotWrittenBack() {
        put(kWithPrior, u"fakefm.desktop"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        QVERIFY(QFile::remove(P(u"sys/applications/fakefm.desktop"_s)));
        QTRY_VERIFY(!Dfm::status(env()).previous.installed);
        const Dfm::Status st = Dfm::status(env());
        QCOMPARE(st.state, Dfm::State::DefaultSetHere);
        QCOMPARE(st.previous.id, u"fakefm.desktop"_s);   // the box says it is not installed any more
        QVERIFY(Dfm::revert(env()).ok());
        bool found = true;
        value(current(), "Default Applications", "inode/directory", &found);
        QVERIFY2(!found, "an entry that names an application that is gone must be removed, not restored");
        QCOMPARE(value(current(), "Default Applications", "text/plain"), u"fakeedit.desktop"_s);
    }
    void whenAnotherProgramChangedTheDefaultNothingIsOverwritten() {
        put(kWithPrior, u"fakefm.desktop"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        const QByteArray changedByOther = Dfm::MimeappsText::with(current(), u"Default Applications"_s, u"inode/directory"_s, u"otherfm.desktop"_s, false);
        put(changedByOther, u"otherfm.desktop"_s);
        const Dfm::Status st = Dfm::status(env());
        QCOMPARE(st.state, Dfm::State::NotDefault);
        QVERIFY(st.staleRecord);
        const Dfm::Result r = Dfm::revert(env());
        QCOMPARE(r.outcome, Dfm::Outcome::NoChange);
        QCOMPARE(r.code, u"changed-by-others"_s);
        QCOMPARE(r.detail, u"Other FM"_s);
        QCOMPARE(r.notRestored, QStringList(u"inode/directory"_s));
        QCOMPARE(current(), changedByOther);   // not touched
        QVERIFY(!hasRecord());                 // nothing of ours is active: the record is obsolete
        QVERIFY(!Dfm::status(env()).staleRecord);
        QVERIFY(!QFileInfo(env().stateDir).exists());
        settle(u"otherfm.desktop"_s);
    }
    void whenOurDefaultIsStillThereButTheRecordIsStaleSettingAgainStartsFresh() {
        put(kPlain, u"autofm.desktop"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        put(Dfm::MimeappsText::with(current(), u"Default Applications"_s, u"inode/directory"_s, u"otherfm.desktop"_s, false), u"otherfm.desktop"_s);
        QVERIFY(Dfm::status(env()).staleRecord);
        const Dfm::Result r = Dfm::setAsDefault(env());   // the old record is replaced by one about the state of NOW
        QVERIFY(r.ok());
        settle(u"explorerqt.desktop"_s);
        QCOMPARE(Dfm::status(env()).previous.id, u"otherfm.desktop"_s);
    }

    // ---- refusals leave everything as it was -----------------------------------------------------------------------------------------------------
    void aReadOnlyMimeappsListIsRefusedWithItsReason() {
        QVERIFY(writeAll(mimeapps(), kPlain, QFile::ReadOwner));
        RestorePerms restore{mimeapps(), QFile::ReadOwner | QFile::WriteOwner};
        settle(u"autofm.desktop"_s);
        const auto before = snapshot();
        const Dfm::Result r = Dfm::setAsDefault(env());
        QCOMPARE(r.outcome, Dfm::Outcome::Refused);
        QCOMPARE(r.code, u"mimeapps-readonly"_s);
        QCOMPARE(r.detail, mimeapps());
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        QCOMPARE(eff(), u"autofm.desktop"_s);
    }
    void ifTheRecordCannotBeKeptNothingIsChanged() {
        QVERIFY(writeAll(mimeapps(), kPlain));
        settle(u"autofm.desktop"_s);
        QVERIFY(QDir().mkpath(recordPath()));   // a folder where the record file must go: it cannot be written, the lock can
        const auto before = snapshot();
        const Dfm::Result r = Dfm::setAsDefault(env());
        QCOMPARE(r.outcome, Dfm::Outcome::Error);
        QCOMPARE(r.code, u"backup-failed"_s);
        QCOMPARE(current(), kPlain);   // the system file was never touched
        QCOMPARE(eff(), u"autofm.desktop"_s);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        QVERIFY(QDir().rmdir(recordPath()));
    }
    void aReadOnlyFileAfterwardsKeepsTheRecordForAnotherTry() {
        QVERIFY(writeAll(mimeapps(), kPlain));
        settle(u"autofm.desktop"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        RestorePerms restore{mimeapps(), QFile::ReadOwner | QFile::WriteOwner};
        QFile::setPermissions(mimeapps(), QFile::ReadOwner);
        const QByteArray frozen = current();
        const Dfm::Result r = Dfm::revert(env());
        QCOMPARE(r.code, u"mimeapps-readonly"_s);
        QCOMPARE(current(), frozen);
        QVERIFY(hasRecord());
        QFile::setPermissions(mimeapps(), QFile::ReadOwner | QFile::WriteOwner);
        QVERIFY(Dfm::revert(env()).ok());
        QCOMPARE(current(), kPlain);
    }
    void aSymlinkedMimeappsListIsNotReplacedByAFile() {
        QVERIFY(writeAll(P(u"dotfiles/mimeapps.list"_s), kPlain));
        QVERIFY(QFile::link(P(u"dotfiles/mimeapps.list"_s), mimeapps()));
        settle(u"autofm.desktop"_s);
        const auto before = snapshot();
        const Dfm::Result r = Dfm::setAsDefault(env());
        QCOMPARE(r.code, u"mimeapps-symlink"_s);
        QCOMPARE(r.outcome, Dfm::Outcome::Refused);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        QVERIFY(QFileInfo(mimeapps()).isSymLink());
    }
    void aFolderWithoutWritePermissionIsRefused() {
        if(::geteuid() == 0) QSKIP("root ignores directory permissions");
        QVERIFY(writeAll(mimeapps(), kPlain));
        settle(u"autofm.desktop"_s);
        RestorePerms restore{P(u"h/.config"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner};
        QFile::setPermissions(P(u"h/.config"_s), QFile::ReadOwner | QFile::ExeOwner);
        const auto before = snapshot();
        const Dfm::Result r = Dfm::setAsDefault(env());
        QCOMPARE(r.code, u"config-dir-unwritable"_s);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
    }
    void aHigherPriorityFileUndoesTheAttempt() {
        // GLib reads <desktop>-mimeapps.list BEFORE mimeapps.list: the choice would silently not take effect
        QCOMPARE(qEnvironmentVariable("XDG_CURRENT_DESKTOP"), u"X-Dfmtest"_s);
        QVERIFY(writeAll(mimeapps(), kPlain));
        QVERIFY(writeAll(P(u"h/.config/x-dfmtest-mimeapps.list"_s), "[Default Applications]\ninode/directory=otherfm.desktop;\n"));
        settle(u"otherfm.desktop"_s);
        const auto before = snapshot();
        const Dfm::Result r = Dfm::setAsDefault(env());
        QCOMPARE(r.outcome, Dfm::Outcome::Error);
        QCOMPARE(r.code, u"overridden"_s);
        QCOMPARE(r.detail, u"x-dfmtest-mimeapps.list"_s);
        QCOMPARE(current(), kPlain);   // put back
        QVERIFY(!hasRecord());
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        settle(u"otherfm.desktop"_s);
    }
    void anUnreadableRecordIsNotGuessedAt() {
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        QVERIFY(writeAll(recordPath(), "{ not json", QFile::ReadOwner | QFile::WriteOwner));
        const QByteArray frozen = current();
        const Dfm::Result r = Dfm::revert(env());
        QCOMPARE(r.code, u"record-unreadable"_s);
        QCOMPARE(current(), frozen);
        QCOMPARE(Dfm::status(env()).state, Dfm::State::DefaultOutside);   // it is the default, and nothing says it can be reverted
    }
    void whenExplorerQtIsAlreadyTheDefaultNothingIsWrittenOrReverted() {
        QVERIFY(writeAll(mimeapps(), "[Default Applications]\ninode/directory=explorerqt.desktop\n"));
        settle(u"explorerqt.desktop"_s);
        QCOMPARE(Dfm::status(env()).state, Dfm::State::DefaultOutside);
        const auto before = snapshot();
        QCOMPARE(Dfm::setAsDefault(env()).code, u"already-default"_s);
        QCOMPARE(Dfm::revert(env()).code, u"no-record"_s);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
    }

    // ---- the box ---------------------------------------------------------------------------------------------------------------------------------
    void theBoxShowsWhatTheSystemSaysAndTheButtonFollows() {
        QVERIFY(writeAll(mimeapps(), kWithPrior));
        settle(u"fakefm.desktop"_s);
        BoxHolder h;
        QWidget* b = h.box;
        QCOMPARE(label(b, "defaultFmCurrent"), u"Fake FM"_s);
        QCOMPARE(toggle(b)->text(), u"Definir como gerenciador de arquivos padrão"_s);
        QVERIFY(toggle(b)->isEnabled());
        QVERIFY(!b->findChild<QLabel*>(u"defaultFmPrevious"_s)->isVisibleTo(b));
        shot(b, u"box-not-default"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        h.box->refresh();
        QCOMPARE(label(b, "defaultFmCurrent"), u"Fake ExplorerQt"_s);
        QCOMPARE(toggle(b)->text(), u"Reverter ao gerenciador anterior"_s);
        QVERIFY(toggle(b)->isEnabled());
        QVERIFY(b->findChild<QLabel*>(u"defaultFmPrevious"_s)->isVisibleTo(b));
        QCOMPARE(label(b, "defaultFmPrevious"), u"Fake FM"_s);   // an explicit entry: no "automatic" remark
        shot(b, u"box-set-here"_s);
        // the system's own choice is said as such
        QVERIFY(Dfm::revert(env()).ok());
        put(kPlain, u"autofm.desktop"_s);
        QVERIFY(Dfm::setAsDefault(env()).ok());
        settle(u"explorerqt.desktop"_s);
        h.box->refresh();
        QCOMPARE(label(b, "defaultFmPrevious"), u"Auto FM (escolha automática do sistema)"_s);
        // the previous one uninstalled
        QVERIFY(QFile::remove(P(u"sys/applications/autofm.desktop"_s)));
        QTRY_VERIFY(!Dfm::status(env()).previous.installed);
        h.box->refresh();
        QCOMPARE(label(b, "defaultFmPrevious"), u"autofm.desktop (não está mais instalado)"_s);
        shot(b, u"box-previous-gone"_s);
        // the default set by somebody else: it says so and offers nothing to revert
        QVERIFY(Dfm::revert(env()).ok());
        put("[Default Applications]\ninode/directory=explorerqt.desktop\n", u"explorerqt.desktop"_s);
        h.box->refresh();
        QCOMPARE(toggle(b)->text(), u"Reverter ao gerenciador anterior"_s);
        QVERIFY(!toggle(b)->isEnabled());
        QVERIFY(label(b, "defaultFmHint").contains(u"não foi definido por este botão"_s));
        shot(b, u"box-outside"_s);
    }
    void withoutALauncherTheButtonIsDisabledWithAHint() {
        QVERIFY(QFile::remove(P(u"h/.local/share/applications/explorerqt.desktop"_s)));
        QTRY_COMPARE(Dfm::status(env()).state, Dfm::State::NotInstalled);
        BoxHolder h;
        QVERIFY(!toggle(h.box)->isEnabled());
        const QString hint = label(h.box, "defaultFmHint");
        QVERIFY2(hint.contains(u"não está instalada como aplicativo"_s) && hint.contains(u"explorerqt.desktop"_s), qPrintable(hint));
        QCOMPARE(toggle(h.box)->toolTip(), hint);
        QVERIFY(h.box->findChild<QLabel*>(u"defaultFmHint"_s)->isVisibleTo(h.box));
        shot(h.box, u"box-not-installed"_s);
        const auto before = snapshot();
        QTest::mouseClick(toggle(h.box), Qt::LeftButton);   // a disabled button does nothing
        QVERIFY(diffOf(before, snapshot()).isEmpty());
    }
    void theButtonSetsAndRevertsThroughItsConfirmation() {
        QVERIFY(writeAll(mimeapps(), kPlain));
        settle(u"autofm.desktop"_s);
        BoxHolder h;
        const auto before = snapshot();
        BoxSeen seen = withBox([&] { QTest::mouseClick(toggle(h.box), Qt::LeftButton); }, u"Definir como padrão"_s);
        QVERIFY(seen.seen);
        QCOMPARE(seen.objectName, u"defaultFmConfirm"_s);
        QCOMPARE(seen.defaultButton, u"Cancelar"_s);   // Enter never changes the system
        QVERIFY2(seen.info.contains(mimeapps()) && seen.info.contains(u"Auto FM"_s) && seen.info.contains(u"Nada é desinstalado"_s), qPrintable(seen.info));
        QVERIFY2(seen.info.contains(u"FileManager1"_s) && seen.info.contains(u"com o arquivo selecionado"_s) && seen.info.contains(u"continua como hoje"_s), qPrintable(seen.info));   // what does NOT change is said
        settle(u"explorerqt.desktop"_s);
        QCOMPARE(Dfm::status(env()).state, Dfm::State::DefaultSetHere);
        QCOMPARE(toggle(h.box)->text(), u"Reverter ao gerenciador anterior"_s);
        QVERIFY(label(h.box, "defaultFmResult").startsWith(u"Pronto: o ExplorerQt agora é o gerenciador"_s));
        QCOMPARE(label(h.box, "defaultFmPrevious"), u"Auto FM (escolha automática do sistema)"_s);
        seen = withBox([&] { QTest::mouseClick(toggle(h.box), Qt::LeftButton); }, u"Reverter"_s);
        QVERIFY(seen.seen);
        QCOMPARE(seen.defaultButton, u"Cancelar"_s);
        QVERIFY2(seen.text.contains(u"Auto FM"_s), qPrintable(seen.text));
        settle(u"autofm.desktop"_s);
        QCOMPARE(current(), kPlain);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        QCOMPARE(toggle(h.box)->text(), u"Definir como gerenciador de arquivos padrão"_s);
        QVERIFY(label(h.box, "defaultFmResult").startsWith(u"Pronto: o gerenciador de arquivos padrão voltou a ser Auto FM"_s));
    }
    void cancellingTheConfirmationChangesNothing() {
        QVERIFY(writeAll(mimeapps(), kPlain));
        settle(u"autofm.desktop"_s);
        BoxHolder h;
        const auto before = snapshot();
        const BoxSeen seen = withBox([&] { QTest::mouseClick(toggle(h.box), Qt::LeftButton); }, u"Cancelar"_s);
        QVERIFY(seen.seen);
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        QCOMPARE(eff(), u"autofm.desktop"_s);
        QCOMPARE(toggle(h.box)->text(), u"Definir como gerenciador de arquivos padrão"_s);
        QVERIFY(toggle(h.box)->isEnabled());
        // Esc closes it the same way
        const BoxSeen esc = withBox([&] { QTest::mouseClick(toggle(h.box), Qt::LeftButton); }, u"nenhum"_s);
        QVERIFY(esc.seen);
        QVERIFY(diffOf(before, snapshot()).isEmpty());
    }
    void aReadOnlyFileShowsTheReasonInABox() {
        QVERIFY(writeAll(mimeapps(), kPlain, QFile::ReadOwner));
        RestorePerms restore{mimeapps(), QFile::ReadOwner | QFile::WriteOwner};
        settle(u"autofm.desktop"_s);
        BoxHolder h;
        const auto before = snapshot();
        BoxSeen confirm;
        BoxSeen message;
        bool second = false;
        // the confirmation is answered "Definir como padrão"; the message that follows is read and closed
        QTimer later;
        later.setInterval(30);
        QElapsedTimer sinceMessage;
        connect(&later, &QTimer::timeout, &later, [&] {
            auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
            if(!box || box->objectName() != u"defaultFmMessage"_s) return;
            if(!sinceMessage.isValid()) { sinceMessage.start(); return; }
            if(sinceMessage.elapsed() < 150 || second) return;
            second = true;
            message.seen = true;
            for(auto* l : box->findChildren<QLabel*>()) {
                if(l->objectName() == u"explorerMsgText"_s) message.text = l->text();
                if(l->objectName() == u"explorerMsgInformative"_s) message.info = l->text();
            }
            if(auto* ok = box->button(QMessageBox::Ok)) ok->click(); else box->reject();
        });
        later.start();
        confirm = withBox([&] { QTest::mouseClick(toggle(h.box), Qt::LeftButton); }, u"Definir como padrão"_s);
        QTRY_VERIFY_WITH_TIMEOUT(message.seen, 5000);
        QVERIFY2(message.text.contains(u"somente leitura"_s) && message.text.contains(mimeapps()) && message.text.contains(u"Nada foi alterado"_s), qPrintable(message.text));
        QVERIFY2(diffOf(before, snapshot()).isEmpty(), qPrintable(diffOf(before, snapshot())));
        QVERIFY(toggle(h.box)->isEnabled());   // it did not hang: another try is possible
    }
    void anExternalChangeShowsWithinOneSecond() {
        QVERIFY(writeAll(mimeapps(), kWithPrior));
        settle(u"fakefm.desktop"_s);
        BoxHolder h;
        QCOMPARE(label(h.box, "defaultFmCurrent"), u"Fake FM"_s);
        QElapsedTimer t;
        t.start();
        // another program sets ExplorerQt (a plain file write, not through the box)
        QVERIFY(writeAll(mimeapps(), "[Default Applications]\ninode/directory=explorerqt.desktop\n"));
        QTRY_COMPARE_WITH_TIMEOUT(label(h.box, "defaultFmCurrent"), u"Fake ExplorerQt"_s, 1000);
        qInfo() << "external change shown after" << t.elapsed() << "ms";
        QVERIFY(t.elapsed() < 1000);
        QVERIFY(!toggle(h.box)->isEnabled());   // set outside the box: no record, nothing to revert
        t.restart();
        QVERIFY(writeAll(mimeapps(), kWithPrior));
        QTRY_COMPARE_WITH_TIMEOUT(label(h.box, "defaultFmCurrent"), u"Fake FM"_s, 1000);
        QVERIFY(toggle(h.box)->isEnabled());
        QCOMPARE(toggle(h.box)->text(), u"Definir como gerenciador de arquivos padrão"_s);
        // an application installed or removed is seen too
        QVERIFY(QFile::remove(P(u"sys/applications/fakefm.desktop"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(label(h.box, "defaultFmCurrent") != u"Fake FM"_s, 1000);
    }
    void theBoxAddsNoInotifyInstance() {
        const auto inotifyFds = [] {
            int n = 0;
            QDirIterator it(u"/proc/self/fd"_s, QDir::Files | QDir::System | QDir::NoDotAndDotDot);
            while(it.hasNext()) { it.next(); if(QFile::symLinkTarget(it.filePath()).contains(u"inotify"_s)) ++n; }
            return n;
        };
        { BoxHolder warm; }   // the singleton watcher exists from here on
        const int before = inotifyFds();
        { BoxHolder a; BoxHolder b; QCoreApplication::processEvents(); }
        QCOMPARE(inotifyFds(), before);
    }
    void thePageOfOtherApplicationsHasTheBoxFirst() {
        BoxHolder keepEnvironment;
        dialog_ = new PreferencesDialog(u"portal"_s);
        dialog_->show();
        QVERIFY(QTest::qWaitForWindowExposed(dialog_));
        QTest::qWait(80);
        const auto boxes = dialog_->findChildren<ExplorerDefaultFmBox*>();
        QCOMPARE(boxes.size(), 1);
        QVERIFY(boxes.first()->isVisibleTo(dialog_));
        auto* portalGroup = dialog_->findChild<QGroupBox*>(u"portalGroup"_s);
        QVERIFY(portalGroup);
        QVERIFY(boxes.first()->mapTo(dialog_, QPoint(0, 0)).y() < portalGroup->mapTo(dialog_, QPoint(0, 0)).y());
        shot(dialog_, u"page"_s);
    }

    // ---- text fit: every state, light / dark, every language, mirrored ---------------------------------------------------------------------------
    void textFitAllStates() {
        QStringList problems;
        for(bool dark : {true, false}) {
            QPalette p = oldPalette_;
            p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3));
            p.setColor(QPalette::WindowText, dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black));
            QApplication::setPalette(p);
            problems += fitSweep(u"pt"_s, dark);
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
    }
    void textFitInEveryLanguage() {
        const QDir qm(QString::fromUtf8(APP_QM_DIR));
        QStringList langs;
        for(const QString& n : qm.entryList({u"pcmanfm-qt_*.qm"_s}, QDir::Files, QDir::Name)) langs << n.mid(11, n.size() - 11 - 3);
        QVERIFY2(langs.size() >= 50, qPrintable(QString::number(langs.size())));
        QStringList problems;
        for(const QString& lang : langs) {
            QTranslator translator;
            if(!translator.load(qm.filePath(u"pcmanfm-qt_"_s + lang + u".qm"_s))) { problems << lang + u": cannot load the catalogue"_s; continue; }
            QCoreApplication::installTranslator(&translator);
            const QLocale loc(lang);
            QGuiApplication::setLayoutDirection(loc.textDirection());
            problems += fitSweep(lang, false);
            QCoreApplication::removeTranslator(&translator);
        }
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
    }
    void aMirroredLayoutFits() {
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        const QStringList problems = fitSweep(u"rtl"_s, false);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
    }

private:
    // the Preferences page with the box in each state, audited (every label fits, nothing is cut, nothing leaves the page)
    QStringList fitSweep(const QString& tag, bool dark) {
        QStringList problems;
        for(int state = 0; state < 6; ++state) {
            // 0 no launcher, 1 not default, 2 set here (previous explicit), 3 set here (system's choice), 4 outside, 5 stale record
            const QString launcher = P(u"h/.local/share/applications/explorerqt.desktop"_s);
            QFile::remove(P(u"h/.config/x-dfmtest-mimeapps.list"_s));
            QDir(env().stateDir).removeRecursively();
            QFile::remove(mimeapps());
            QFile::remove(launcher);
            desktop(launcher, u"Fake ExplorerQt"_s, P(u"bin/fake-explorerqt"_s), true);
            QByteArray file;
            QString want = u"autofm.desktop"_s;
            if(state == 2) { file = kWithPrior; want = u"fakefm.desktop"_s; }
            if(!file.isEmpty() && !writeAll(mimeapps(), file)) { problems << tag + u": cannot write the fixture"_s; continue; }
            settleQuiet(want, problems, tag);
            if(state == 0) {
                QFile::remove(launcher);
                for(int i = 0; i < 100 && Dfm::status(env()).state != Dfm::State::NotInstalled; ++i) QTest::qWait(50);
            }
            if(state == 2 || state == 3 || state == 5) {
                if(!Dfm::setAsDefault(env()).ok()) { problems << tag + u": cannot set"_s; continue; }
                settleQuiet(u"explorerqt.desktop"_s, problems, tag);
            }
            if(state == 4) { writeAll(mimeapps(), "[Default Applications]\ninode/directory=explorerqt.desktop\n"); settleQuiet(u"explorerqt.desktop"_s, problems, tag); }
            if(state == 5) {
                writeAll(mimeapps(), "[Default Applications]\ninode/directory=otherfm.desktop\n");
                settleQuiet(u"otherfm.desktop"_s, problems, tag);
            }
            ExplorerDefaultFmBox::setEnvironmentForTesting(new Dfm::Environment(env()));
            auto* d = new PreferencesDialog(u"portal"_s);
            dialog_ = d;
            d->show();
            QTest::qWaitForWindowExposed(d);
            QTest::qWait(60);
            if(state == 2) {   // the result line after a revert/set is on screen too
                if(auto* r = d->findChild<QLabel*>(u"defaultFmResult"_s)) { r->setText(QCoreApplication::translate("PCManFM::ExplorerDefaultFmBox", "Pronto: o gerenciador de arquivos padrão voltou a ser %1.").arg(u"Fake FM"_s)); r->show(); }
                QTest::qWait(80);   // the page lays out again (and may get its scroll bar) like after a real answer
            }
            const QString name = QStringLiteral("%1 state %2 %3").arg(tag).arg(state).arg(dark ? u"dark"_s : u"light"_s);
            TextFit::Audit a(name);
            a.run(d);
            // the page also holds the portal groups (swept in every state by tests/portalprefs, not in every language): this test answers for the box
            for(const auto& issue : a.issues()) if(issue.widget.contains(u"defaultFm"_s)) problems << issue.str();
            problems += TextFit::screenLimitProblems(a.limited(), {}, 0);
            // the page never scrolls sideways
            if(auto* page = d->findChild<QScrollArea*>(u"portalPage"_s)) {
                if(page->widget()->width() > page->viewport()->width()) problems << name + u": the page is wider than its area"_s;
                for(QLabel* l : page->widget()->findChildren<QLabel*>()) {
                    if(!l->isVisibleTo(page->widget()) || l->text().isEmpty()) continue;
                    const QRect r(l->mapTo(page->widget(), QPoint(0, 0)), l->size());
                    if(r.right() >= page->viewport()->width() || r.left() < 0) problems << name + QStringLiteral(": %1 leaves the area").arg(l->objectName());
                }
            }
            if(tag == u"pt"_s) shot(d, QStringLiteral("fit-state%1-%2").arg(state).arg(dark ? u"dark"_s : u"light"_s));
            d->close();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            ExplorerDefaultFmBox::setEnvironmentForTesting(nullptr);
        }
        QDir(env().stateDir).removeRecursively();
        QFile::remove(mimeapps());
        return problems;
    }
    void settleQuiet(const QString& id, QStringList& problems, const QString& tag) {
        for(int i = 0; i < 100 && eff() != id; ++i) QTest::qWait(50);
        if(eff() != id) problems << tag + u": the system did not settle on "_s + id;
    }
};

int main(int argc, char** argv) {
    // The private tree, BEFORE any GLib call: the user's real configuration is never looked at.
    const QString base = QFileInfo(u"/dev/shm"_s).isWritable() ? u"/dev/shm"_s : QDir::tempPath();
    QTemporaryDir root(base + u"/dfm-XXXXXX"_s);
    if(!root.isValid()) return 2;
    g_root = root.path();
    for(const char* d : {"h/.config", "h/.cache", "h/.local/share/applications", "h/.local/state", "sys/applications", "bin"}) QDir().mkpath(P(QString::fromLatin1(d)));
    qputenv("HOME", P(u"h"_s).toUtf8());
    qputenv("XDG_CONFIG_HOME", P(u"h/.config"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", P(u"h/.cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", P(u"h/.local/share"_s).toUtf8());
    qputenv("XDG_STATE_HOME", P(u"h/.local/state"_s).toUtf8());
    qputenv("XDG_DATA_DIRS", P(u"sys"_s).toUtf8());
    qputenv("XDG_CONFIG_DIRS", P(u"none"_s).toUtf8());
    qputenv("XDG_CURRENT_DESKTOP", "X-Dfmtest");
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("GIO_USE_VFS", "local");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "system");   // the source language of the page (Portuguese)
    qunsetenv("LANGUAGE");
    qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("defaultfm-test"));
    Fm::FolderConfig::init(P(u"folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    DefaultFmTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_defaultfm.moc"
