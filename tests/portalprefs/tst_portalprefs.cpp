// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Batch FD-9: the page «Usar este diálogo em outros aplicativos» (Use this dialog in other apps) of Preferences (opt-in of the file portal). Everything runs with a private HOME/XDG and with the
// directories of the ExplorerPortalOptIn module pointed at a sandbox; the test compares the whole tree before/after each action to prove that nothing is
// written outside what the module writes (the private portals.conf and the registry), that nothing is written before «Ativar» (Turn on) and that the program never touches the
// «arquivos do sistema» (system files; it only shows them as a command).
//   PORTALPREFS_SHOTS=<dir>  writes a capture of each state (light/dark) so you can look at them yourself.
#include "application.h"
#include "explorermessagebox.h"
#include "explorerportalelevate.h"
#include "explorerportalpage.h"
#include "explorersafetext.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractButton>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QTranslator>
#include <QtTest>

#include <signal.h>
#include <sys/stat.h>
#include <cerrno>
#include <unistd.h>
#include <functional>
#include <cmath>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace Opt = ExplorerPortalOptIn;
namespace Elev = ExplorerPortalElevate;

namespace {

double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) { const double x = luminance(a), y = luminance(b); return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05); }

QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Link, dark ? QColor(0x60, 0xcd, 0xff) : QColor(0, 0x67, 0xb8)); p.setColor(QPalette::ToolTipBase, base); p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, dark ? QColor(0xa0, 0xa0, 0xa0) : QColor(0x60, 0x60, 0x60));
    return p;
}

bool writeFile(const QString& path, const QByteArray& data, QFileDevice::Permissions perms = {}) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(data);
    f.close();
    if(perms) f.setPermissions(perms);
    return true;
}
QByteArray readFile(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

// path -> "d" | "f:<sha256>:<mode>" | "l:<target>" for everything below `root` (symlinks are not followed)
QMap<QString, QString> snapshot(const QString& root) {
    QMap<QString, QString> out;
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    const QDir base(root);
    while(it.hasNext()) {
        const QString p = it.next();
        const QFileInfo fi(p);
        const QString rel = base.relativeFilePath(p);
        if(fi.isSymLink()) out[rel] = u"l:"_s + fi.symLinkTarget();
        else if(fi.isDir()) out[rel] = u"d"_s;
        else out[rel] = u"f:"_s + QString::fromLatin1(QCryptographicHash::hash(readFile(p), QCryptographicHash::Sha256).toHex()) + u":"_s + QString::number(int(QFile::permissions(p)), 16);
    }
    return out;
}
QStringList filesOf(const QMap<QString, QString>& s) {
    QStringList l;
    for(auto it = s.constBegin(); it != s.constEnd(); ++it) if(it.value() != u"d"_s) l << it.key();
    return l;
}
// names that differ (added, removed or changed content/mode)
QStringList difference(const QMap<QString, QString>& before, const QMap<QString, QString>& after) {
    QStringList out;
    for(auto it = after.constBegin(); it != after.constEnd(); ++it) if(before.value(it.key()) != it.value()) out << it.key();
    for(auto it = before.constBegin(); it != before.constEnd(); ++it) if(!after.contains(it.key())) out << it.key();
    out.sort();
    return out;
}

// the FILES that differ (new directories on the way to a new file do not count)
QStringList fileDifference(const QMap<QString, QString>& before, const QMap<QString, QString>& after) {
    QStringList out;
    for(const QString& n : difference(before, after)) if(after.value(n, before.value(n)) != u"d"_s) out << n;
    return out;
}

// Where sandboxes live: the root script refuses a prefix below /tmp, /var/tmp, /run... and the sandbox prefix is the one the stand-in hands to the real
// script, so the first of these that the script accepts is used (TMPDIR of the gates is below the scratch dir; a runner with TMPDIR=/tmp falls back).
QString sandboxBase() {
    static const QString base = [] {
        for(const QString& c : {QDir::tempPath(), QString::fromUtf8(APP_QM_DIR), QDir::homePath()})
            if(ExplorerPortalElevate::prefixIsValid(c + u"/pp-ABCDEF/app"_s)) return c;
        return QDir::tempPath();
    }();
    return base;
}

// A sandbox for the module: every directory it reads or writes lives below `root`. `systemFiles` = the two inert files + the program they name.
struct Sandbox {
    QTemporaryDir tmp{sandboxBase() + u"/pp-XXXXXX"_s};
    QString root;     // below tmp, may have a hostile name
    Opt::Dirs dirs;
    QString appDir;   // <prefix>/libexec of a fake installed copy (script present)
    QString prefix;

    explicit Sandbox(const QString& dirName = QString(), bool systemFiles = true, bool script = true) {
        root = tmp.path() + QLatin1Char('/') + (dirName.isEmpty() ? u"r"_s : dirName);
        QDir().mkpath(root);
        dirs.configHome = root + u"/cfg"_s;
        dirs.configDirs = {root + u"/etc/xdg"_s};
        dirs.sysConfDir = root + u"/etc"_s;
        dirs.dataHome = root + u"/data"_s;
        dirs.dataDirs = {root + u"/usr/share"_s};
        dirs.dataDir = root + u"/usr/share"_s;
        dirs.serviceDirs = {dirs.dataHome + u"/dbus-1/services"_s, dirs.dataDir + u"/dbus-1/services"_s};
        dirs.portalDir = dirs.dataDir + u"/xdg-desktop-portal/portals"_s;
        dirs.stateDir = root + u"/state/explorerqt/portal-optin"_s;
        prefix = tmp.path() + u"/app"_s;
        appDir = prefix + u"/libexec"_s;
        writeFile(root + u"/etc/xdg-desktop-portal/portals.conf"_s, "[preferred]\ndefault=gtk\n");   // what the portal uses today
        if(systemFiles) {
            const QString backend = appDir + u"/explorerqt-portal"_s;
            writeFile(backend, "#!/bin/sh\nexit 0\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            writeFile(dirs.portalDir + u"/explorerqt.portal"_s, "[portal]\nDBusName=org.freedesktop.impl.portal.desktop.explorerqt\nInterfaces=org.freedesktop.impl.portal.FileChooser\nUseIn=x-explorerqt-optin\n");
            writeFile(dirs.dataDir + u"/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s,
                      ("[D-BUS Service]\nName=org.freedesktop.impl.portal.desktop.explorerqt\nExec=" + backend.toUtf8() + " --backend\n"));
        }
        if(script) writeFile(prefix + u"/share/explorerqt/portal/portal-system-files.sh"_s, "#!/bin/sh\nexit 99\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QDir().mkpath(appDir);
    }
    QString userConf() const { return dirs.configHome + u"/xdg-desktop-portal/portals.conf"_s; }
    QString expectedCommand() const { return prefix + u"/share/explorerqt/portal/portal-system-files.sh install --prefix "_s + prefix; }
    ExplorerPortalPage::Environment environment() const { ExplorerPortalPage::Environment e; e.dirs = dirs; e.appDir = appDir; return e; }
};

bool showAndWait(QWidget* w) {
    w->show();
    const bool ok = QTest::qWaitForWindowExposed(w);
    QTest::qWait(80);   // fonts / palette events rebuild panels in the first ~80 ms of a show
    return ok;
}


// ---- the elevation (polkit) tests: a STAND-IN for pkexec that only records its argv and, in "run" mode, runs the very same constant script/rm
// against a sandbox root (no root, no real /usr). It is injected through Environment::elevator (EXPLORER_TEST_HOOKS builds only).
const QString kSrc = QString::fromUtf8(PORTALPREFS_SOURCE_DIR);

QString allowedPrograms() { return u"/usr/bin/sh /usr/bin/mktemp /usr/bin/rm /usr/bin/install /usr/bin/grep /usr/bin/cat"_s; }

// the constant scripts against a sandbox: /usr/share and the dpkg lists move below the sandbox, `-o root -g root` is dropped (nothing else is changed)
QString sandboxedScript(const char* script, const QString& sysroot, const QString& dpkgDir) {
    QString s = QString::fromLatin1(script);
    s.replace(u"/usr/share"_s, sysroot + u"/usr/share"_s);
    s.replace(u"/var/lib/dpkg/info"_s, dpkgDir);
    s.replace(u" -o root -g root"_s, QString());
    return s;
}
// runs `sh -c script name args...` like pkexec would (as the current user, TMPDIR = `tmpDir` when given); -99 = it did not end in time
int runSh(const QString& script, const QStringList& args, const QString& tmpDir = QString(), int timeoutMs = 15000) {
    QProcess p;
    if(!tmpDir.isEmpty()) { QProcessEnvironment env = QProcessEnvironment::systemEnvironment(); env.insert(u"TMPDIR"_s, tmpDir); p.setProcessEnvironment(env); }
    p.start(u"/usr/bin/sh"_s, QStringList{u"-c"_s, script, u"explorerqt-system-files"_s} + args);
    if(!p.waitForFinished(timeoutMs)) { p.kill(); p.waitForFinished(2000); return -99; }
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -98;
}

// templates (the real ones of packaging/portal), a fake script and the backend program of an "installed copy" at `prefix`
void addInstalledCopy(const QString& prefix) {
    const QString dir = prefix + u"/share/explorerqt/portal"_s;
    QDir().mkpath(dir);
    for(const QString& name : {u"explorerqt.portal"_s, u"org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s}) {
        QFile::remove(dir + u"/"_s + name);
        QFile::copy(kSrc + u"/packaging/portal/"_s + name, dir + u"/"_s + name);
    }
    writeFile(dir + u"/portal-system-files.sh"_s, "#!/bin/sh\nexit 99\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    writeFile(prefix + u"/libexec/explorerqt-portal"_s, "#!/bin/sh\nexit 0\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

struct Stub {
    QString dir;
    explicit Stub(const QString& parent, const QString& sysroot) : dir(parent + u"/stub"_s) {
        QDir().mkpath(dir);
        setMode(u"rc126"_s);
        writeFile(dir + u"/sysroot"_s, sysroot.toUtf8());
        writeFile(dir + u"/dpkg"_s, (parent + u"/dpkg"_s).toUtf8());
        writeFile(dir + u"/pkexec"_s, R"SH(#!/bin/sh
d=$(dirname "$0")
n=$(cat "$d/count" 2>/dev/null || echo 0); n=$((n+1)); echo $n > "$d/count"
: > "$d/argv.$n"; for a in "$@"; do printf '%s\0' "$a" >> "$d/argv.$n"; done
echo $$ > "$d/pid.$n"
[ "$1" = --disable-internal-agent ] && shift
prog=$1; shift
mode=$(cat "$d/mode")
sysroot=$(cat "$d/sysroot")
dpkg=$(cat "$d/dpkg")
case "$mode" in
  rc*) code=${mode#rc}; [ "$code" = 127 ] && echo "No authentication agent found." >&2; exit "$code" ;;
  sleep) exec sleep 30 ;;
  stubborn*) trap '' TERM; i=0; while [ $i -lt ${mode#stubborn} ]; do sleep 1; i=$((i+1)); done; exit 0 ;;   # ignores SIGTERM for N seconds (a root-owned child, in effect)
  run)
    if [ -f "$d/swap" ]; then SYSROOT="$sysroot" DPKG="$dpkg" sh "$d/swap"; fi
    # the same constant script the real pkexec would hand to /usr/bin/sh, with /usr/share and the dpkg lists below the sandbox and no -o root -g root
    script=$(printf '%s' "$2" | sed -e "s#/usr/share#$sysroot/usr/share#g" -e "s#/var/lib/dpkg/info#$dpkg#g" -e 's# -o root -g root##g')
    shift 2
    exec "$prog" -c "$script" "$@" ;;
esac
exit 99
)SH", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    void setMode(const QString& mode) { writeFile(dir + u"/mode"_s, mode.toUtf8()); }
    QString path() const { return dir + u"/pkexec"_s; }
    int calls() const { return QString::fromUtf8(readFile(dir + u"/count"_s)).trimmed().toInt(); }
    QStringList argv(int n = 1) const {
        QStringList out;
        for(const QByteArray& a : readFile(dir + u"/argv."_s + QString::number(n)).split('\0')) out << QString::fromUtf8(a);
        if(!out.isEmpty() && out.last().isEmpty()) out.removeLast();
        return out;
    }
    QString recorded(const QString& name, int n = 1) const { return QString::fromUtf8(readFile(dir + u"/"_s + name + u"."_s + QString::number(n))); }
    // a shell snippet run (as the user) right before the elevated script, i.e. AFTER the confirmation: $SYSROOT and $DPKG say where the sandbox is
    void setSwap(const QString& scriptText) { writeFile(dir + u"/swap"_s, scriptText.toUtf8()); }
};

// the page with an installed copy and a stub elevator, over a sandbox
struct Rig {
    Sandbox sb;
    Stub stub;
    explicit Rig(bool filesOurs = false, const QString& mode = u"run"_s)
        : sb({}, /*systemFiles=*/false), stub(sb.tmp.path(), sb.root) {
        addInstalledCopy(sb.prefix);
        stub.setMode(mode);
        QDir().mkpath(sb.tmp.path() + u"/dpkg"_s);
        if(filesOurs) {
            writeFile(sb.dirs.portalDir + u"/explorerqt.portal"_s, Elev::expectedPortal());
            writeFile(sb.dirs.dataDir + u"/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s, Elev::expectedService(sb.prefix));
        }
    }
    ExplorerPortalPage::Environment env() const {
        ExplorerPortalPage::Environment e = sb.environment();
        e.elevator = stub.path();
        e.dpkgInfoDir = sb.tmp.path() + u"/dpkg"_s;
        return e;
    }
    QString portalDest() const { return sb.dirs.portalDir + u"/explorerqt.portal"_s; }
    QString serviceDest() const { return sb.dirs.dataDir + u"/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s; }
};

// the private directories the app makes for the rendered files (must not outlive an action)
QStringList workDirs() { return QDir(QDir::tempPath()).entryList({u"explorerqt-portal-*"_s}, QDir::Dirs | QDir::NoDotAndDotDot); }


// w31 FD-6b: Portuguese words and accented letters that must not appear in an English session (the page, its boxes and the results of the actions).
QString portugueseIn(const QString& text) {
    QString plain = Qt::mightBeRichText(text) ? QTextDocumentFragment::fromHtml(text).toPlainText() : text;
    static const QRegularExpression accents(u"[áàâãéêíóôõúç]"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression words(u"\\b(não|nada|foi|arquivos?|senha|janela|sistema|falhou|concluído|cancelad[oa]|cancelar|remover|instalar|instalando|removendo|ativad[oa]|ativar|"
                                          u"desativar|estado|acima|abaixo|aplicativos?|diálogo|opção|programa|pasta|caminho|encontr\\w+|você|uma?|dos|das|pelo|pela|para|que|com|"
                                          u"ligam|ficam|pode|mostra|pede|grava|apaga)\\b"_s, QRegularExpression::CaseInsensitiveOption);
    const auto a = accents.match(plain);
    if(a.hasMatch()) return a.captured(0);
    const auto w = words.match(plain);
    return w.hasMatch() ? w.captured(0) : QString();
}

struct BoxSeen {
    bool seen = false;
    QString text, info, answered, buttons, defaultButton;
    QList<int> formats;   // textFormat of the main and informative labels
    QString title;
};

}  // namespace

class PortalPrefsTest : public QObject {
    Q_OBJECT
    QTemporaryDir home_;
    QPalette oldPalette_;
    QString shotDir_;
    QPointer<PreferencesDialog> dialog_;

    PreferencesDialog* open(const ExplorerPortalPage::Environment& env, bool select = true) {
        ExplorerPortalPage::setEnvironmentForTesting(&env);
        dialog_ = new PreferencesDialog(select ? u"portal"_s : QString());
        if(!showAndWait(dialog_)) return nullptr;
        return dialog_;
    }
    void closeDialog() {
        if(dialog_) dialog_->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!dialog_);
    }
    template<class T> T* find(const QString& name) { return dialog_ ? dialog_->findChild<T*>(name) : nullptr; }
    QString labelText(const QString& name) { auto* l = find<QLabel>(name); return l ? l->text() : QStringLiteral("<missing %1>").arg(name); }

    // Runs `action` (which ends in a modal ExplorerMessageBox); the poller reads the box (after its first 150 ms: the panel rebuilds in the first ~80 ms) and answers OK.
    BoxSeen withBox(const std::function<void()>& action) {
        BoxSeen seen;
        QElapsedTimer sinceSeen;
        QTimer poll;
        poll.setInterval(25);
        connect(&poll, &QTimer::timeout, &poll, [&] {
            auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
            if(!box) return;
            if(!sinceSeen.isValid()) { sinceSeen.start(); return; }
            if(sinceSeen.elapsed() < 150) return;
            seen.seen = true;
            seen.title = box->windowTitle();
            for(auto* l : box->findChildren<QLabel*>()) {
                if(l->objectName() == u"explorerMsgText"_s) { seen.text = l->text(); seen.formats << int(l->textFormat()); }
                if(l->objectName() == u"explorerMsgInformative"_s) { seen.info = l->text(); seen.formats << int(l->textFormat()); }
            }
            if(auto* ok = box->button(QMessageBox::Ok)) ok->click(); else box->reject();
        });
        QTimer watchdog;
        watchdog.setSingleShot(true);
        connect(&watchdog, &QTimer::timeout, &watchdog, [] { if(QWidget* m = QApplication::activeModalWidget()) m->close(); });
        poll.start();
        watchdog.start(6000);
        action();
        return seen;
    }

    // Runs `action` (which opens a confirmation box); the poller reads it and presses the button named `answer` (none named: closes it).
    BoxSeen withButton(const std::function<void()>& action, const QString& answer, const std::function<void(ExplorerMessageBox*)>& inspect = {}) {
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
            for(auto* l : box->findChildren<QLabel*>()) {
                if(l->objectName() == u"explorerMsgText"_s) { seen.text = l->text(); seen.formats << int(l->textFormat()); }
                if(l->objectName() == u"explorerMsgInformative"_s) { seen.info = l->text(); seen.formats << int(l->textFormat()); }
            }
            QAbstractButton* target = nullptr;
            for(auto* b : box->findChildren<QAbstractButton*>()) {
                QString t = b->text(); t.remove(u'&');
                seen.buttons += t + u"|"_s;
                if(t == answer) target = b;
            }
            if(auto* f = qobject_cast<QAbstractButton*>(box->focusWidget())) { seen.defaultButton = f->text(); seen.defaultButton.remove(u'&'); }
            if(!shotDir_.isEmpty()) box->grab().save(shotDir_ + u"/box-"_s + QString::number(++boxShots_) + (QApplication::palette().color(QPalette::Window).lightness() < 128 ? u"-dark"_s : u"-light"_s) + u".png"_s);
            if(inspect) inspect(box);
            if(onBox_) onBox_(box);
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
    std::function<void(ExplorerMessageBox*)> onBox_;
    int boxShots_ = 0;
    // the state line of the files group: waits until the elevated action is over (the running text carries "…")
    QString waitForResult() {
        auto* l = find<QLabel>(u"portalElevateState"_s);
        if(!l) return QStringLiteral("<no state label>");
        [&] { QTRY_VERIFY_WITH_TIMEOUT(l->isVisibleTo(dialog_) && !l->text().contains(u"..."_s), 20000); }();
        return l->text();
    }
    QPushButton* button(const char* name) { return find<QPushButton>(QString::fromLatin1(name)); }
    bool buttonShown(const char* name) { auto* b = button(name); return b && b->isVisibleTo(dialog_); }
    QStringList argvAbsolutePrograms(const QStringList& argv) {   // the program words of the elevated command that are absolute paths
        QStringList out;
        for(const QString& a : argv) if(a.startsWith(u'/')) out << a;
        return out;
    }
    // runs the real constant script against `sysroot` (no root): -o root -g root dropped, /usr/share moved below the sysroot
    int runScript(const QString& sysroot, const QString& portal, const QString& service, const QString& prefix) {
        QString script = QString::fromLatin1(Elev::kInstallScript);
        script.replace(u"/usr/share"_s, sysroot + u"/usr/share"_s);
        script.replace(u" -o root -g root"_s, QString());
        QProcess p;
        p.start(u"/usr/bin/sh"_s, {u"-c"_s, script, u"x"_s, portal, service, prefix});
        if(!p.waitForFinished(15000)) { p.kill(); return -99; }
        return p.exitCode();
    }
    // clicks the toggle and returns what the box said (seen=false when no box opened)
    BoxSeen clickToggle() {
        auto* b = find<QPushButton>(u"portalToggle"_s);
        if(!b) return {};
        return withBox([b] { QTest::mouseClick(b, Qt::LeftButton); });
    }
    QStringList legibility(QWidget* d, const QString& tag) {
        QStringList problems;
        const QPixmap pm = d->grab();
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal dpr = pm.devicePixelRatio();
        auto ink = [&](const QRect& logical, const QString& what) {
            const QRect r = QRect(QPoint(int(logical.left() * dpr), int(logical.top() * dpr)), QPoint(int((logical.right() + 1) * dpr) - 1, int((logical.bottom() + 1) * dpr) - 1)).intersected(img.rect());
            if(r.width() < 4 || r.height() < 4) return;
            QHash<QRgb, int> hist;
            for(int y = r.top(); y <= r.bottom(); ++y) for(int x = r.left(); x <= r.right(); ++x) ++hist[img.pixel(x, y)];
            QColor bg; int best = -1;
            for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > best) { best = it.value(); bg = QColor::fromRgba(it.key()); }
            double top = 0; QColor fg = bg;
            for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) { const double c = contrastOf(QColor::fromRgba(it.key()), bg); if(c > top) { top = c; fg = QColor::fromRgba(it.key()); } }
            if(top < 4.5) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1 < 4.5").arg(tag, what, fg.name(), bg.name()).arg(top, 0, 'f', 2);
        };
        auto* page = d->findChild<QWidget*>(u"portalPage"_s);
        for(QLabel* l : page->findChildren<QLabel*>()) {
            if(!l->isVisibleTo(d) || l->text().trimmed().isEmpty() || l->visibleRegion().isEmpty()) continue;
            // a label the page scrolled (to follow the focus) until only a sliver shows has no legible ink to measure
            if(l->visibleRegion().boundingRect().height() < std::min(l->height(), 2 * l->fontMetrics().height())) continue;
            ink(QRect(l->mapTo(d, QPoint(0, 0)), l->size()), QStringLiteral("label \"%1\"").arg(l->text().left(30)));
        }
        for(QPushButton* b : page->findChildren<QPushButton*>()) {
            if(!b->isVisibleTo(d) || !b->isEnabled() || b->visibleRegion().isEmpty()) continue;
            ink(QRect(b->mapTo(d, QPoint(0, 0)), b->size()).marginsRemoved(QMargins(5, 4, 5, 4)), QStringLiteral("button \"%1\"").arg(b->text()));
        }
        return problems;
    }
    void setScheme(bool dark) { QApplication::setPalette(appPalette(dark)); QCoreApplication::processEvents(); }

    // the page in a state, for the text-fit / capture sweeps
    enum class State { MissingFiles, MissingScript, Ready, JustEnabled, EnabledOpened, ModifiedByOthers, Installable, Installing, InstallFailed, InstallDone, Removable };
    void prepare(Sandbox& sb, State s) {
        if(s == State::EnabledOpened || s == State::ModifiedByOthers) {
            const Opt::Result r = Opt::enable(sb.dirs);
            QVERIFY2(r.outcome == Opt::Outcome::Done, qPrintable(r.code));
            if(s == State::ModifiedByOthers) { QFile f(sb.userConf()); QVERIFY(f.open(QIODevice::Append)); f.write("# by somebody else\n"); }
        }
    }
    void shot(const QString& name, bool dark) {
        if(shotDir_.isEmpty() || !dialog_) return;
        dialog_->grab().save(shotDir_ + QLatin1Char('/') + name + (dark ? u"-dark"_s : u"-light"_s) + u".png"_s);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(home_.isValid());
        shotDir_ = qEnvironmentVariable("PORTALPREFS_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        qputenv("EXPLORER_DIALOG_CHROME", "translucent"); qputenv("EXPLORER_DIALOG_SHADOW", "0");
        qputenv("EXPLORER_MSGBOX_CHROME", "translucent"); qputenv("EXPLORER_MSGBOX_SHADOW", "0");
        oldPalette_ = QApplication::palette();
    }
    void cleanup() {
        if(dialog_) dialog_->close();
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QDialog*>(w) && w->isVisible()) w->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        ExplorerPortalPage::setEnvironmentForTesting(nullptr);
        Elev::setSignalFunctionForTesting(nullptr);
        Elev::setMaxWaitForTesting(0);
        Elev::setEscalationForTesting(0);
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
        QApplication::setPalette(oldPalette_);
        QGuiApplication::clipboard()->clear();
    }

    // ---- the list on the left: how it looks, how it behaves, the system around it; every row opens its own page
    void theListIsInItsOrderAndEveryRowOpensItsPage() {
        Sandbox sb;
        auto* d = open(sb.environment(), false);
        QVERIFY(d);
        auto* list = d->findChild<QListWidget*>(u"listWidget"_s);
        auto* stack = d->findChild<QStackedWidget*>(u"stackedWidget"_s);
        QVERIFY(list && stack);
        const QList<QPair<QString, QString>> pages{
            {u"ui"_s, u"Interface do usuário"_s}, {u"display"_s, u"Exibição"_s}, {u"thumbnail"_s, u"Miniaturas"_s}, {u"language"_s, u"Idioma"_s},
            {u"behavior"_s, u"Comportamento"_s}, {u"folders"_s, u"Pastas"_s}, {u"libraries"_s, u"Bibliotecas"_s},
            {u"volume"_s, u"Volume"_s}, {u"portal"_s, u"Outros aplicativos"_s}, {u"advanced"_s, u"Avançado"_s}};
        QCOMPARE(list->count(), int(pages.size()));
        QCOMPARE(stack->count(), int(pages.size()));
        QCOMPARE(list->currentRow(), 0);   // asked for no page: the first
        QCOMPARE(stack->currentWidget()->objectName(), u"uiPage"_s);
        const auto check = [&](int row) {
            QCOMPARE(list->currentRow(), row);
            QWidget* page = d->findChild<QWidget*>(pages.at(row).first + u"Page"_s);
            QVERIFY(page);
            QCOMPARE(stack->currentWidget(), page);
            QVERIFY2(page->isVisible(), qPrintable(pages.at(row).first));
        };
        // real clicks, each row from another one
        for(const int row : {1, 0, 2, 3, 4, 5, 6, 7, 8, 9, 0}) {
            const QString shown = list->item(row)->text();
            // (the names of the .ui are English in the source: this program has no catalogue loaded for them)
            if(row == 3 || row == 5 || row == 6 || row == 8) QCOMPARE(shown, pages.at(row).second);
            QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(list->item(row)).center());
            check(row);
        }
        // by name, in this window and in a new one (--show-pref, the "no terminal" warning that asks for "advanced")
        for(int row = int(pages.size()) - 1; row >= 0; --row) {
            d->selectPage(pages.at(row).first);
            check(row);
        }
        for(int row = 0; row < pages.size(); ++row) {
            PreferencesDialog fresh(pages.at(row).first);
            QCOMPARE(fresh.findChild<QListWidget*>(u"listWidget"_s)->currentRow(), row);
            QCOMPARE(fresh.findChild<QStackedWidget*>(u"stackedWidget"_s)->currentWidget()->objectName(), pages.at(row).first + u"Page"_s);
        }
    }

    // ---- (a) the plain explanation: optional, reversible, only for apps that use the portal; no promise
    void theTextExplainsWhatItDoesWithoutPromising() {
        Sandbox sb;
        QVERIFY(open(sb.environment()));
        const QString all = labelText(u"portalIntro"_s) + u"\n"_s + labelText(u"portalScope"_s) + u"\n"_s + labelText(u"portalReversible"_s);
        for(const QString& must : {u"opcional"_s, u"reversível"_s, u"portal"_s, u"Flatpak"_s, u"GTK"_s, u"Qt"_s, u"não dá para garantir"_s, u"Nada é gravado enquanto você não ativar"_s})
            QVERIFY2(all.contains(must), qPrintable(must));
        for(const char* name : {"portalIntro", "portalScope", "portalReversible", "portalStatusState", "portalStatusConf", "portalFilesText", "portalFilesCommand", "portalRestartText", "portalRestartCommand"}) {
            auto* l = find<QLabel>(QString::fromLatin1(name));
            QVERIFY2(l, name);
            QCOMPARE(l->textFormat(), Qt::PlainText);   // paths and commands are never markup
            QVERIFY2(l->wordWrap(), name);
        }
    }

    // ---- (f) initial state: off; opening, looking and closing the page writes nothing, anywhere
    void initialStateIsOffAndNothingIsWritten() {
        Sandbox sb;
        const auto before = snapshot(sb.tmp.path());
        const auto homeBefore = snapshot(home_.path());
        auto* d = open(sb.environment());
        QVERIFY(d);
        QCOMPARE(labelText(u"portalStatusFiles"_s), u"instalados"_s);
        QCOMPARE(labelText(u"portalStatusBackend"_s), u"encontrado"_s);
        QCOMPARE(labelText(u"portalStatusState"_s), u"desativado"_s);
        QCOMPARE(labelText(u"portalStatusConf"_s), sb.userConf());
        auto* toggle = find<QPushButton>(u"portalToggle"_s);
        QVERIFY(toggle && toggle->isEnabled());
        QCOMPARE(toggle->text(), u"Ativar"_s);
        QVERIFY(!find<QWidget>(u"portalFilesBox"_s)->isVisibleTo(d));      // nothing is missing: no command
        QVERIFY(!find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));    // nothing was done: nothing to restart
        closeDialog();
        QCOMPARE(difference(before, snapshot(sb.tmp.path())), QStringList());
        QCOMPARE(difference(homeBefore, snapshot(home_.path())).filter(u"portal"_s, Qt::CaseInsensitive), QStringList());   // nothing of ours in the (private) HOME either
    }
    void pressingOkOrApplyKeepsTheOptInOutOfSettings() {
        Sandbox sb;
        auto* d = open(sb.environment());
        QVERIFY(d);
        d->accept();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto after = snapshot(home_.path());
        for(auto it = after.constBegin(); it != after.constEnd(); ++it)
            if(it.value().startsWith(u"f"_s)) QVERIFY2(!readFile(home_.path() + QLatin1Char('/') + it.key()).toLower().contains("portal"), qPrintable(it.key()));
        QVERIFY(!QFileInfo::exists(sb.userConf()));
    }

    // ---- (b) enable: writes only the private portals.conf (+ the module's own record), the status follows; disable restores everything
    void enableWritesOnlyThePrivateConfAndDisableRestoresIt() {
        Sandbox sb;
        const auto before = snapshot(sb.tmp.path());
        auto* d = open(sb.environment());
        QVERIFY(d);
        const BoxSeen seen = clickToggle();
        QVERIFY2(!seen.seen, qPrintable(seen.text));
        QVERIFY(QFileInfo(sb.userConf()).isFile());
        const QByteArray conf = readFile(sb.userConf());
        QVERIFY2(conf.contains("org.freedesktop.impl.portal.FileChooser=explorerqt;gtk"), conf.constData());
        QVERIFY(conf.contains("default=gtk"));   // copied from the system file (the user's file replaces it, it does not merge)
        const auto during = snapshot(sb.tmp.path());
        for(const QString& name : difference(before, during))
            QVERIFY2(name.startsWith(u"r/cfg"_s) || name.startsWith(u"r/state"_s), qPrintable(u"written outside the module's own files: "_s + name));
        QVERIFY(difference(before, during).contains(u"r/cfg/xdg-desktop-portal/portals.conf"_s));
        // the status shows the truth
        QCOMPARE(labelText(u"portalStatusState"_s), u"ativado"_s);
        auto* toggle = find<QPushButton>(u"portalToggle"_s);
        QCOMPARE(toggle->text(), u"Desativar"_s);
        QVERIFY(toggle->isEnabled());
        QVERIFY(find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));
        QCOMPARE(Opt::status(sb.dirs).mode, Opt::Mode::Enabled);
        // the system files were not touched by the page
        for(const QString& name : difference(before, during)) QVERIFY2(!name.startsWith(u"r/usr"_s) && !name.startsWith(u"r/etc"_s) && !name.startsWith(u"r/data"_s), qPrintable(name));

        const BoxSeen seen2 = clickToggle();
        QVERIFY2(!seen2.seen, qPrintable(seen2.text));
        QVERIFY(!QFileInfo::exists(sb.userConf()));
        QCOMPARE(labelText(u"portalStatusState"_s), u"desativado"_s);
        QCOMPARE(toggle->text(), u"Ativar"_s);
        QVERIFY(find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));   // disabling needs the restart too
        QCOMPARE(filesOf(snapshot(sb.tmp.path())), filesOf(before));     // every file back (no record, no backup, no conf)
        QCOMPARE(Opt::status(sb.dirs).mode, Opt::Mode::Disabled);
    }
    void aUserConfThatAlreadyExistedIsRestoredByteForByte() {
        Sandbox sb;
        const QByteArray original = "# my portals\n[preferred]\ndefault=gnome;gtk\norg.freedesktop.impl.portal.Secret=gnome-keyring\n\n# end\n";
        QVERIFY(writeFile(sb.userConf(), original, QFile::ReadOwner | QFile::WriteOwner));
        const auto before = snapshot(sb.tmp.path());
        QVERIFY(open(sb.environment()));
        QVERIFY(!clickToggle().seen);
        const QByteArray now = readFile(sb.userConf());
        QVERIFY(now != original && now.contains("explorerqt;gnome;gtk") && now.contains("# my portals") && now.contains("# end"));
        QVERIFY(QFileInfo::exists(sb.dirs.stateDir + u"/original-portals.conf"_s));   // the verified backup exists BEFORE the edit
        QCOMPARE(readFile(sb.dirs.stateDir + u"/original-portals.conf"_s), original);
        QVERIFY(!clickToggle().seen);
        QCOMPARE(readFile(sb.userConf()), original);
        QCOMPARE(filesOf(snapshot(sb.tmp.path())), filesOf(before));
        QCOMPARE(snapshot(sb.tmp.path())[u"r/cfg/xdg-desktop-portal/portals.conf"_s], before[u"r/cfg/xdg-desktop-portal/portals.conf"_s]);   // same bytes AND mode
    }
    void theStatusIsReadAgainWhenThePageIsOpenedAgain() {
        Sandbox sb;
        QVERIFY(open(sb.environment()));
        QVERIFY(!clickToggle().seen);
        closeDialog();
        QVERIFY(open(sb.environment()));
        QCOMPARE(labelText(u"portalStatusState"_s), u"ativado"_s);
        QCOMPARE(find<QPushButton>(u"portalToggle"_s)->text(), u"Desativar"_s);
        QVERIFY(!find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(dialog_));   // the notice belongs to the action done in THIS window
    }

    // ---- w31 (profile): the dialog the OTHER apps get must read the settings.conf of the profile the user's explorer runs with (icons, light/dark, language)
    ExplorerPortalPage::Environment envWithProfile(const Sandbox& sb, const QString& profile) {
        ExplorerPortalPage::Environment e = sb.environment();
        e.profile = profile;
        return e;
    }
    QJsonObject recordOf(const Sandbox& sb) {
        const QJsonDocument doc = QJsonDocument::fromJson(readFile(sb.dirs.stateDir + u"/state.json"_s));
        return doc.object();
    }
    void aProfileNameIsOnlyValidWithTheCharactersTheAppAccepts() {
        for(const QString& ok : QStringList{u"visual-preview"_s, u"default"_s, u"a"_s, u"A_b-9"_s, QString(64, u'x')}) QVERIFY2(Opt::isValidProfileName(ok), qPrintable(ok));
        for(const QString& bad : QStringList{QString(), u"../x"_s, u"a/b"_s, u".."_s, u"a b"_s, u"x\n"_s, u"\nx"_s, u"x\r"_s, u"a\tb"_s, u"é"_s, u"a.b"_s, u"x\u202e"_s, u"x\u0000y"_s, QString(65, u'x'), u"-p"_s, u"--file-dialog"_s, u"-style"_s})
            QVERIFY2(!Opt::isValidProfileName(bad), qPrintable(bad.toHtmlEscaped()));
        QVERIFY(Opt::isValidProfileName(u"a-p"_s) && Opt::isValidProfileName(u"_-"_s));   // a dash inside is fine; at the start the value would look like an option
    }
    void activatingRecordsTheProfileOfTheAppAndThePageShowsIt() {
        Sandbox sb;
        QVERIFY(open(envWithProfile(sb, u"visual-preview"_s)));
        QCOMPARE(find<QWidget>(u"portalStatusProfile"_s)->isVisibleTo(dialog_), false);   // nothing to say while it is off
        QVERIFY(!clickToggle().seen);
        QCOMPARE(Opt::status(sb.dirs).profile, u"visual-preview"_s);
        QCOMPARE(Opt::recordedProfile(sb.dirs), u"visual-preview"_s);
        QCOMPARE(recordOf(sb).value(u"profile"_s).toString(), u"visual-preview"_s);
        QVERIFY(find<QWidget>(u"portalStatusProfile"_s)->isVisibleTo(dialog_));
        QCOMPARE(labelText(u"portalStatusProfile"_s), u"visual-preview"_s);
        QVERIFY(!find<QPushButton>(u"portalUseProfile"_s)->isVisibleTo(dialog_));   // already this one
        QVERIFY(!clickToggle().seen);   // Desativar: the record (and with it the profile) is gone
        QCOMPARE(Opt::recordedProfile(sb.dirs), QString());
        QVERIFY(!QFileInfo::exists(sb.dirs.stateDir + u"/state.json"_s));
        closeDialog();
        QVERIFY(open(envWithProfile(sb, u"other-one"_s)));   // activating again from ANOTHER profile records that one
        QVERIFY(!clickToggle().seen);
        QCOMPARE(Opt::recordedProfile(sb.dirs), u"other-one"_s);
    }
    // THE user's real case: the option was turned on by a build that recorded no profile. The page offers the profile of this app; one click writes it
    // into the record ONLY: portals.conf, its backup and every hash stay byte for byte, no restart, and Desativar still restores everything.
    void anOptInMadeBeforeTheProfileExistedGetsItWithoutRedoingPortalsConf_data() {
        QTest::addColumn<bool>("userConfExisted");
        QTest::newRow("portals.conf created by us") << false;
        QTest::newRow("portals.conf the user already had") << true;
    }
    void anOptInMadeBeforeTheProfileExistedGetsItWithoutRedoingPortalsConf() {
        QFETCH(bool, userConfExisted);
        Sandbox sb;
        const QByteArray original = "# my portals\n[preferred]\ndefault=gnome;gtk\n";
        if(userConfExisted) QVERIFY(writeFile(sb.userConf(), original, QFile::ReadOwner | QFile::WriteOwner));
        const auto beforeAll = snapshot(sb.tmp.path());
        QCOMPARE(Opt::enable(sb.dirs).outcome, Opt::Outcome::Done);   // what the previous version did: no profile
        QVERIFY(!recordOf(sb).contains(u"profile"_s));
        QCOMPARE(Opt::recordedProfile(sb.dirs), QString());
        const auto enabled = snapshot(sb.tmp.path());
        const QJsonObject recordBefore = recordOf(sb);
        QVERIFY(open(envWithProfile(sb, u"visual-preview"_s)));
        QCOMPARE(labelText(u"portalStatusState"_s), u"ativado"_s);
        QCOMPARE(labelText(u"portalStatusProfile"_s), u"default"_s);   // no profile recorded = the default one, as before
        auto* use = find<QPushButton>(u"portalUseProfile"_s);
        QVERIFY(use && use->isVisibleTo(dialog_) && use->isEnabled());
        QCOMPARE(use->text(), u"Usar o perfil atual (visual-preview)"_s);
        QVERIFY(!find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(dialog_));
        const BoxSeen seen = withBox([use] { QTest::mouseClick(use, Qt::LeftButton); });
        QVERIFY2(!seen.seen, qPrintable(seen.text));
        // the page
        QCOMPARE(labelText(u"portalStatusProfile"_s), u"visual-preview"_s);
        QVERIFY(!use->isVisibleTo(dialog_));
        QVERIFY(find<QWidget>(u"portalProfileNote"_s)->isVisibleTo(dialog_));
        QVERIFY2(labelText(u"portalProfileNote"_s).contains(u"visual-preview"_s), qPrintable(labelText(u"portalProfileNote"_s)));
        QVERIFY(!find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(dialog_));   // nothing to restart: the backend reads the record at every request
        // the files: ONLY the record changed; portals.conf (bytes AND mode) and the backup are the very same ones
        const auto after = snapshot(sb.tmp.path());
        QStringList changed = fileDifference(enabled, after);
        QCOMPARE(changed, QStringList{u"r/state/explorerqt/portal-optin/state.json"_s});
        QCOMPARE(after.value(u"r/cfg/xdg-desktop-portal/portals.conf"_s), enabled.value(u"r/cfg/xdg-desktop-portal/portals.conf"_s));
        if(userConfExisted) QCOMPARE(after.value(u"r/state/explorerqt/portal-optin/original-portals.conf"_s), enabled.value(u"r/state/explorerqt/portal-optin/original-portals.conf"_s));
        QJsonObject recordAfter = recordOf(sb);
        QCOMPARE(recordAfter.value(u"profile"_s).toString(), u"visual-preview"_s);
        recordAfter.remove(u"profile"_s);
        for(const QString& k : {u"when"_s}) { recordAfter.remove(k); }
        QJsonObject was = recordBefore;
        was.remove(u"when"_s);
        QCOMPARE(recordAfter, was);   // every other field (target, shas, existedBefore, createdDir, perms) untouched: no hash is broken
        // still "Enabled" for the module, the backend reads the profile, a second click is a no-op and Desativar undoes the ORIGINAL change
        QCOMPARE(Opt::status(sb.dirs).mode, Opt::Mode::Enabled);
        QCOMPARE(Opt::recordedProfile(sb.dirs), u"visual-preview"_s);
        QCOMPARE(Opt::setProfile(sb.dirs, u"visual-preview"_s).outcome, Opt::Outcome::NoChange);
        QVERIFY(!clickToggle().seen);
        QCOMPARE(Opt::status(sb.dirs).mode, Opt::Mode::Disabled);
        QCOMPARE(filesOf(snapshot(sb.tmp.path())), filesOf(beforeAll));
        if(userConfExisted) QCOMPARE(readFile(sb.userConf()), original);
    }
    void theUseProfileButtonOnlyAppearsWhenThereIsSomethingToChange() {
        Sandbox sb;
        QVERIFY(open(envWithProfile(sb, u"visual-preview"_s)));
        QVERIFY(!find<QPushButton>(u"portalUseProfile"_s)->isVisibleTo(dialog_));   // off
        QVERIFY(!clickToggle().seen);
        QVERIFY(!find<QPushButton>(u"portalUseProfile"_s)->isVisibleTo(dialog_));   // on, same profile
        closeDialog();
        QVERIFY(open(envWithProfile(sb, u"default"_s)));                             // another app profile than the recorded one: offered
        QVERIFY(find<QPushButton>(u"portalUseProfile"_s)->isVisibleTo(dialog_));
        QCOMPARE(find<QPushButton>(u"portalUseProfile"_s)->text(), u"Usar o perfil atual (default)"_s);
        QVERIFY(find<QPushButton>(u"portalUseProfile"_s)->focusPolicy() != Qt::NoFocus);
        QVERIFY(find<QPushButton>(u"portalUseProfile"_s)->accessibleDescription().size() > 10);
    }
    void aHostileProfileIsNeverRecordedNorReturnedByTheBackendSide() {
        Sandbox sb;
        for(const QString& bad : QStringList{u"../x"_s, u"a b"_s, u"x\n"_s, u"--file-dialog/x"_s, QString(65, u'a'), u"é"_s}) {
            QCOMPARE(Opt::enable(sb.dirs, bad).outcome, Opt::Outcome::Done);   // activating still works: the profile is simply not recorded
            QVERIFY2(!recordOf(sb).contains(u"profile"_s), qPrintable(bad.toHtmlEscaped()));
            QCOMPARE(Opt::recordedProfile(sb.dirs), QString());
            QCOMPARE(Opt::setProfile(sb.dirs, bad).code, u"invalid-profile"_s);
            QCOMPARE(Opt::disable(sb.dirs).outcome, Opt::Outcome::Done);
        }
        // a record written by hand (or by a hostile program) with an unsafe name: valid for everything else, ignored for the profile
        QCOMPARE(Opt::enable(sb.dirs, u"ok-name"_s).outcome, Opt::Outcome::Done);
        const QByteArray good = readFile(sb.dirs.stateDir + u"/state.json"_s);
        for(const QString& bad : QStringList{u"../x"_s, u"a b"_s, u"x\n"_s, u"x\ny"_s, u"a/b"_s, QString(65, u'a'), u""_s}) {
            QJsonObject o = QJsonDocument::fromJson(good).object();
            o.insert(u"profile"_s, bad);
            QVERIFY(writeFile(sb.dirs.stateDir + u"/state.json"_s, QJsonDocument(o).toJson(), QFile::ReadOwner | QFile::WriteOwner));
            QCOMPARE(Opt::recordedProfile(sb.dirs), QString());
            QCOMPARE(Opt::status(sb.dirs).mode, Opt::Mode::Enabled);   // the rest of the record is still good
            QCOMPARE(Opt::status(sb.dirs).profile, QString());
        }
        QJsonObject notAString = QJsonDocument::fromJson(good).object();
        notAString.insert(u"profile"_s, QJsonArray{u"a"_s});
        QVERIFY(writeFile(sb.dirs.stateDir + u"/state.json"_s, QJsonDocument(notAString).toJson(), QFile::ReadOwner | QFile::WriteOwner));
        QCOMPARE(Opt::recordedProfile(sb.dirs), QString());
        // a FIFO where the record should be must never block the backend (it reads this at every request)
        QVERIFY(QFile::remove(sb.dirs.stateDir + u"/state.json"_s));
        QCOMPARE(::mkfifo(QFile::encodeName(sb.dirs.stateDir + u"/state.json"_s).constData(), 0600), 0);
        QElapsedTimer t; t.start();
        QCOMPARE(Opt::recordedProfile(sb.dirs), QString());
        QVERIFY2(t.elapsed() < 1000, qPrintable(QString::number(t.elapsed())));
        QVERIFY(QFile::remove(sb.dirs.stateDir + u"/state.json"_s));
        QCOMPARE(Opt::recordedProfile(sb.dirs), QString());   // nothing at all
    }
    void settingTheProfileNeedsALiveRecordAndNeverTouchesAnythingElse() {
        Sandbox sb;
        const auto before = snapshot(sb.tmp.path());
        QCOMPARE(Opt::setProfile(sb.dirs, u"visual-preview"_s).code, u"no-record"_s);
        QCOMPARE(filesOf(snapshot(sb.tmp.path())), filesOf(before));   // no file is left behind
        QCOMPARE(Opt::enable(sb.dirs).outcome, Opt::Outcome::Done);
        QVERIFY(QFile::remove(sb.userConf()));       // the file is gone: the record is stale, nothing of ours is active
        QCOMPARE(Opt::setProfile(sb.dirs, u"visual-preview"_s).code, u"not-enabled"_s);
        QCOMPARE(Opt::recordedProfile(sb.dirs), QString());
        QVERIFY(writeFile(sb.dirs.stateDir + u"/state.json"_s, "not json", QFile::ReadOwner | QFile::WriteOwner));
        QCOMPARE(Opt::setProfile(sb.dirs, u"visual-preview"_s).code, u"state-corrupt"_s);
        QCOMPARE(readFile(sb.dirs.stateDir + u"/state.json"_s), QByteArray("not json"));
    }

    // ---- (e) refusals and errors: an ExplorerMessageBox in plain text, nothing changed
    void aConfChangedByOthersIsRefusedWithAMessageAndStaysUntouched() {
        Sandbox sb;
        QVERIFY(open(sb.environment()));
        QVERIFY(!clickToggle().seen);
        { QFile f(sb.userConf()); QVERIFY(f.open(QIODevice::Append)); f.write("# edited by another tool\n"); }
        const QByteArray edited = readFile(sb.userConf());
        const auto before = snapshot(sb.tmp.path());
        dialog_->findChild<ExplorerPortalPage*>()->refresh();
        QCOMPARE(find<QPushButton>(u"portalToggle"_s)->text(), u"Desativar"_s);
        QVERIFY(labelText(u"portalStatusState"_s).contains(u"alterado por outro programa"_s));
        const BoxSeen seen = clickToggle();
        QVERIFY(seen.seen);
        QVERIFY2(seen.text.contains(u"alterado por outro programa"_s) && seen.text.contains(u"não mexeu em nada"_s), qPrintable(seen.text));
        QVERIFY2(seen.info.contains(sb.userConf()), qPrintable(seen.info));
        QVERIFY2(seen.info.contains(u"--forget"_s), qPrintable(seen.info));   // how to leave the situation
        for(int f : seen.formats) QCOMPARE(f, int(Qt::PlainText));
        QCOMPARE(seen.title, u"Usar este diálogo em outros aplicativos"_s);
        QCOMPARE(readFile(sb.userConf()), edited);                            // not edited, not restored
        QCOMPARE(difference(before, snapshot(sb.tmp.path())), QStringList());
        QVERIFY(find<QPushButton>(u"portalToggle"_s)->isEnabled());           // can try again after fixing the file
    }
    void aFileNameIsShownAsPlainTextAndCleaned() {
        // a directory called <b>x&amp;, with an RLO and a line break in the name: shown as written, never as markup, never reordering the text
        const QString hostile = QStringLiteral("<b>x&amp;<a href=y>z\u202Egpj.exe");
        Sandbox sb(hostile);
        QVERIFY(open(sb.environment()));
        QVERIFY(!clickToggle().seen);
        { QFile f(sb.userConf()); QVERIFY(f.open(QIODevice::Append)); f.write("x\n"); }
        const BoxSeen seen = clickToggle();
        QVERIFY(seen.seen);
        const QString safe = PCManFM::explorerSafeText(sb.userConf());
        QVERIFY2(safe != sb.userConf() && safe.contains(QChar(0xFFFD)), "the RLO must have been cleaned");
        QVERIFY2(seen.info.contains(safe), qPrintable(seen.info));
        QVERIFY(!seen.info.contains(QChar(0x202E)));
        QVERIFY2(seen.info.contains(u"<b>x&amp;<a href=y>z"_s), "the markup characters are kept as text");
        for(int f : seen.formats) QCOMPARE(f, int(Qt::PlainText));
        auto* conf = find<QLabel>(u"portalStatusConf"_s);
        QCOMPARE(conf->text(), safe);
        QCOMPARE(conf->textFormat(), Qt::PlainText);
        QVERIFY(!conf->text().contains(QChar(0x202E)));
        QVERIFY(conf->openExternalLinks() == false && conf->textInteractionFlags() == Qt::TextSelectableByMouse);   // a link in the name cannot be clicked
    }
    void aWriteThatCannotHappenIsReportedAndNothingIsLost() {
        if(geteuid() == 0) QSKIP("permissions do not stop root");
        {   // (1) the user already had a portals.conf and the folder of our record cannot be created: no backup, so nothing is edited
            Sandbox sb;
            const QByteArray original = "[preferred]\ndefault=gnome\n";
            QVERIFY(writeFile(sb.userConf(), original, QFile::ReadOwner | QFile::WriteOwner));
            QDir().mkpath(sb.root + u"/state"_s);
            QFile::setPermissions(sb.root + u"/state"_s, QFile::ReadOwner | QFile::ExeOwner);
            const auto before = snapshot(sb.tmp.path());
            QVERIFY(open(sb.environment()));
            const BoxSeen seen = clickToggle();
            QFile::setPermissions(sb.root + u"/state"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QVERIFY(seen.seen);
            QVERIFY2(seen.text.contains(u"Nada foi alterado"_s) || seen.text.contains(u"nada foi alterado"_s) || seen.text.contains(u"Por isso nada foi alterado"_s), qPrintable(seen.text));
            QVERIFY2(!seen.text.contains(u"código"_s), qPrintable(seen.text));   // a message a person can read, not a code
            QCOMPARE(readFile(sb.userConf()), original);
            QCOMPARE(difference(before, snapshot(sb.tmp.path())), QStringList());
            QCOMPARE(labelText(u"portalStatusState"_s), u"desativado"_s);
            closeDialog();
        }
        {   // (2) no permission to create the user's config folder at all
            Sandbox sb;
            QDir().mkpath(sb.dirs.configHome);
            QFile::setPermissions(sb.dirs.configHome, QFile::ReadOwner | QFile::ExeOwner);
            const auto before = snapshot(sb.tmp.path());
            QVERIFY(open(sb.environment()));
            const BoxSeen seen = clickToggle();
            QFile::setPermissions(sb.dirs.configHome, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QVERIFY(seen.seen);
            QVERIFY2(seen.text.contains(u"Não foi possível"_s), qPrintable(seen.text));
            QVERIFY(!QFileInfo::exists(sb.userConf()));
            QCOMPARE(difference(before, snapshot(sb.tmp.path())).filter(u"portals.conf"_s), QStringList());
            QCOMPARE(labelText(u"portalStatusState"_s), u"desativado"_s);
        }
    }
    void aSymlinkedConfAndAFileChooserNoneAreExplained() {
        Sandbox sb;
        QVERIFY(writeFile(sb.root + u"/dotfiles/portals.conf"_s, "[preferred]\ndefault=gtk\n"));
        QDir().mkpath(sb.dirs.configHome + u"/xdg-desktop-portal"_s);
        QVERIFY(QFile::link(sb.root + u"/dotfiles/portals.conf"_s, sb.userConf()));
        QVERIFY(open(sb.environment()));
        const BoxSeen seen = clickToggle();
        QVERIFY(seen.seen);
        QVERIFY2(seen.text.contains(u"link simbólico"_s), qPrintable(seen.text));
        QVERIFY(QFileInfo(sb.userConf()).isSymLink());
        QCOMPARE(readFile(sb.root + u"/dotfiles/portals.conf"_s), QByteArray("[preferred]\ndefault=gtk\n"));
    }

    // ---- (c) the system files are missing: the exact command, a copy button, and the program does nothing about it
    void missingSystemFilesShowTheExactCommandAndNeverInstallAnything() {
        Sandbox sb({}, /*systemFiles=*/false);
        const auto before = snapshot(sb.tmp.path());
        auto* d = open(sb.environment());
        QVERIFY(d);
        QCOMPARE(labelText(u"portalStatusFiles"_s), u"não instalados"_s);
        QCOMPARE(labelText(u"portalStatusBackend"_s), u"não encontrado"_s);
        auto* toggle = find<QPushButton>(u"portalToggle"_s);
        QVERIFY(!toggle->isEnabled());   // cannot be enabled without the files: the command is the way
        QVERIFY(find<QWidget>(u"portalFilesBox"_s)->isVisibleTo(d));
        const QString expected = sb.expectedCommand();
        QCOMPARE(labelText(u"portalFilesCommand"_s), expected);
        QVERIFY(expected.endsWith(u"/share/explorerqt/portal/portal-system-files.sh install --prefix "_s + sb.prefix));
        QVERIFY(QFileInfo(sb.prefix + u"/share/explorerqt/portal/portal-system-files.sh"_s).isFile());   // the real path of the script that is installed
        const QString text = labelText(u"portalFilesText"_s);
        QVERIFY2(text.contains(u"administrador"_s) && text.contains(u"/usr/share"_s), qPrintable(text));
        QVERIFY(!find<QLabel>(u"portalFilesCopied"_s)->isVisibleTo(d));
        auto* copy = find<QPushButton>(u"portalFilesCopy"_s);
        QVERIFY(copy && copy->isVisibleTo(d) && copy->isEnabled());
        QTest::mouseClick(copy, Qt::LeftButton);
        QCOMPARE(QGuiApplication::clipboard()->text(), expected);
        QVERIFY(find<QLabel>(u"portalFilesCopied"_s)->isVisibleTo(d));
        closeDialog();
        QCOMPARE(difference(before, snapshot(sb.tmp.path())), QStringList());   // not even the two files: the program shows the command, nothing else
        QVERIFY(!QFileInfo::exists(sb.dirs.portalDir + u"/explorerqt.portal"_s));
    }
    void aCopyBehindACurrentLinkUsesTheStablePath() {
        QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
        const QString version = t.path() + u"/opt/explorerqt/1.2.3"_s;
        QVERIFY(writeFile(version + u"/share/explorerqt/portal/portal-system-files.sh"_s, "#!/bin/sh\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QDir().mkpath(version + u"/libexec"_s);
        QVERIFY(QFile::link(version, t.path() + u"/opt/explorerqt/current"_s));
        const auto c = ExplorerPortalPage::systemFilesCommand(version + u"/libexec"_s);
        QCOMPARE(c.problem, QString());
        QCOMPARE(c.prefix, t.path() + u"/opt/explorerqt/current"_s);
        QCOMPARE(c.script, t.path() + u"/opt/explorerqt/current/share/explorerqt/portal/portal-system-files.sh"_s);
        QCOMPARE(c.command, c.script + u" install --prefix "_s + c.prefix);
        // the same copy reached through `current` itself
        QCOMPARE(ExplorerPortalPage::systemFilesCommand(t.path() + u"/opt/explorerqt/current/libexec"_s).prefix, c.prefix);
    }
    void aRootlessCopyFromTheDebShowsTheCommandWithTheStableCurrentPath() {
        // what `install-stable.sh --from-deb` leaves: <dest>/<version>-<sha>/{libexec/explorerqt, share/explorerqt/portal/*} + the `current` link;
        // the program runs from the version folder (applicationDirPath resolves the link), the command must name the stable `current` path
        Sandbox sb({}, /*systemFiles=*/false, /*script=*/false);
        QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
        const QString dest = t.path() + u"/opt/explorerqt"_s;
        const QString version = dest + u"/0.2.0-abc"_s;
        QVERIFY(writeFile(version + u"/libexec/explorerqt"_s, "#!/bin/sh\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeFile(version + u"/libexec/explorerqt-portal"_s, "#!/bin/sh\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeFile(version + u"/share/explorerqt/portal/portal-system-files.sh"_s, "#!/bin/sh\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeFile(version + u"/share/explorerqt/portal/explorerqt.portal"_s, "[portal]\n"));
        QVERIFY(writeFile(version + u"/share/explorerqt/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s, "[D-BUS Service]\n"));
        QVERIFY(QFile::link(u"0.2.0-abc"_s, dest + u"/current"_s));   // relative, like the installer's link
        ExplorerPortalPage::Environment env; env.dirs = sb.dirs; env.appDir = version + u"/libexec"_s;
        auto* d = open(env);
        QVERIFY(d);
        const QString stable = dest + u"/current"_s;
        QVERIFY(find<QWidget>(u"portalFilesBox"_s)->isVisibleTo(d));
        QCOMPARE(labelText(u"portalFilesCommand"_s), stable + u"/share/explorerqt/portal/portal-system-files.sh install --prefix "_s + stable);
        QVERIFY(!labelText(u"portalFilesCommand"_s).contains(u"0.2.0-abc"_s));
        auto* copy = find<QPushButton>(u"portalFilesCopy"_s);
        QVERIFY(copy && copy->isVisibleTo(d));
        closeDialog();
    }
    void noScriptOrAPrefixTheScriptRefusesShowNoCommand() {
        {   // no script next to the program (a development build): an honest text, no invented command, no copy button
            Sandbox sb({}, false, /*script=*/false);
            auto* d = open(sb.environment());
            QVERIFY(d);
            QVERIFY(find<QWidget>(u"portalFilesBox"_s)->isVisibleTo(d));
            QVERIFY(!find<QLabel>(u"portalFilesCommand"_s)->isVisibleTo(d));
            QVERIFY(!find<QPushButton>(u"portalFilesCopy"_s)->isVisibleTo(d));
            QVERIFY2(labelText(u"portalFilesText"_s).contains(u"portal-system-files.sh"_s), qPrintable(labelText(u"portalFilesText"_s)));
            QCOMPARE(ExplorerPortalPage::systemFilesCommand(sb.appDir).problem, u"script-not-found"_s);
            closeDialog();
        }
        {   // a prefix with a blank: the script would refuse it, so no command is offered
            QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
            const QString prefix = t.path() + u"/with space"_s;
            QVERIFY(writeFile(prefix + u"/share/explorerqt/portal/portal-system-files.sh"_s, "#!/bin/sh\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
            QDir().mkpath(prefix + u"/libexec"_s);
            const auto c = ExplorerPortalPage::systemFilesCommand(prefix + u"/libexec"_s);
            QCOMPARE(c.problem, u"prefix-unsupported"_s);
            QVERIFY(c.command.isEmpty());
        }
    }
    void withTheFilesInstalledThereIsNoCommandAndTheBackendIsChecked() {
        Sandbox sb;
        QFile::remove(sb.appDir + u"/explorerqt-portal"_s);   // the .service names a program that is gone
        auto* d = open(sb.environment());
        QVERIFY(d);
        QCOMPARE(labelText(u"portalStatusFiles"_s), u"instalados"_s);
        QCOMPARE(labelText(u"portalStatusBackend"_s), u"não encontrado"_s);
        QVERIFY(!find<QPushButton>(u"portalToggle"_s)->isEnabled());
        QVERIFY(find<QWidget>(u"portalFilesBox"_s)->isVisibleTo(d));
        QVERIFY(labelText(u"portalFilesText"_s).contains(u"não foi encontrado"_s));
    }

    // ---- (d) after enabling/disabling: restart notice with the exact command and a copy button; the program restarts nothing
    void afterEnablingTheRestartCommandIsOfferedAndCopied() {
        Sandbox sb;
        auto* d = open(sb.environment());
        QVERIFY(d);
        QVERIFY(!clickToggle().seen);
        auto* box = find<QWidget>(u"portalRestartBox"_s);
        QVERIFY(box->isVisibleTo(d));
        QCOMPARE(labelText(u"portalRestartCommand"_s), u"systemctl --user restart xdg-desktop-portal"_s);
        const QString text = labelText(u"portalRestartText"_s);
        QVERIFY2(text.contains(u"encerre e inicie a sessão"_s) && text.contains(u"não reinicia o portal"_s), qPrintable(text));
        QVERIFY(!find<QLabel>(u"portalRestartCopied"_s)->isVisibleTo(d));
        QTest::mouseClick(find<QPushButton>(u"portalRestartCopy"_s), Qt::LeftButton);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"systemctl --user restart xdg-desktop-portal"_s);
        QVERIFY(find<QLabel>(u"portalRestartCopied"_s)->isVisibleTo(d));
        QCOMPARE(QString::fromLatin1(Opt::kRestartCommand), u"systemctl --user restart xdg-desktop-portal"_s);
        QGuiApplication::clipboard()->clear();
        QVERIFY(!clickToggle().seen);   // disabling asks for the restart as well, and the copy button works again
        QTest::mouseClick(find<QPushButton>(u"portalRestartCopy"_s), Qt::LeftButton);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"systemctl --user restart xdg-desktop-portal"_s);
    }

    // ---- (g) keyboard: Tab order, Space activates, Esc is the dialog's
    void theTabOrderInsideThePageIsToggleThenCopyButtons() {
        Sandbox sb;
        auto* d = open(sb.environment());
        QVERIFY(d);
        d->activateWindow();
        QTRY_VERIFY(d->isActiveWindow());
        auto* toggle = find<QPushButton>(u"portalToggle"_s);
        toggle->setFocus(Qt::TabFocusReason);
        QTRY_VERIFY(toggle->hasFocus());
        QTest::keyClick(toggle, Qt::Key_Space);   // from the keyboard
        QCOMPARE(Opt::status(sb.dirs).mode, Opt::Mode::Enabled);
        QTRY_VERIFY(find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));
        auto* page = find<QWidget>(u"portalPage"_s);
        QStringList order;   // the stops of the page going forward from the toggle
        QWidget* cur = toggle;
        for(int i = 0; i < 4; ++i) {
            QTest::keyClick(d, Qt::Key_Tab);
            cur = d->focusWidget();
            QVERIFY(cur);
            if(!page->isAncestorOf(cur)) break;
            order << cur->objectName();
        }
        QCOMPARE(order, QStringList{u"portalRestartCopy"_s});
        QTest::keyClick(d, Qt::Key_Backtab);
        QCOMPARE(d->focusWidget(), static_cast<QWidget*>(find<QPushButton>(u"portalRestartCopy"_s)));
        QTest::keyClick(d, Qt::Key_Backtab);
        QCOMPARE(d->focusWidget(), static_cast<QWidget*>(toggle));
        // Space on the copy button copies
        find<QPushButton>(u"portalRestartCopy"_s)->setFocus(Qt::TabFocusReason);
        QTest::keyClick(d->focusWidget(), Qt::Key_Space);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"systemctl --user restart xdg-desktop-portal"_s);
    }
    void withMissingFilesTheOnlyStopIsTheCopyButton() {
        Sandbox sb({}, false);
        auto* d = open(sb.environment());
        QVERIFY(d);
        QVERIFY(!find<QPushButton>(u"portalToggle"_s)->isEnabled());
        QCOMPARE(find<QPushButton>(u"portalToggle"_s)->focusPolicy() != Qt::NoFocus, true);   // a disabled button is skipped by Tab: the copy button is the first stop
        auto* copy = find<QPushButton>(u"portalFilesCopy"_s);
        QVERIFY(copy->focusPolicy() != Qt::NoFocus && copy->isEnabled() && copy->isVisibleTo(d));
        QVERIFY(!find<QWidget>(u"portalPage"_s)->hasFocus());
        QCOMPARE(find<QWidget>(u"portalPage"_s)->focusPolicy(), Qt::NoFocus);   // no empty tab stop for the scroll area itself
        QVERIFY(!find<QLabel>(u"portalFilesCommand"_s)->textInteractionFlags().testFlag(Qt::TextSelectableByKeyboard));   // no stop on texts: the copy button is the way
    }


    // ======================================================================================================================================
    // Install / remove the two system files through polkit (pkexec): the elevated command, the confirmation, the results, the lifecycle.
    // ======================================================================================================================================

    // (a)+(b) the exact elevated argv (ONE datum of the user: the prefix), the content root generated, the automatic refresh, nothing touched outside the sandbox
    void installAsksOnceRunsOnlySystemBinariesAndRefreshesByItself() {
        Rig rig;
        const auto rootBefore = snapshot(rig.sb.root), prefixBefore = snapshot(rig.sb.prefix), homeBefore = snapshot(home_.path());
        const QStringList workBefore = workDirs();
        auto* d = open(rig.env());
        QVERIFY(d);
        QCOMPARE(labelText(u"portalStatusFiles"_s), u"não instalados"_s);
        QVERIFY(buttonShown("portalInstallSystem") && !buttonShown("portalRemoveSystem"));
        QVERIFY(button("portalInstallSystem")->isEnabled());
        QCOMPARE(button("portalInstallSystem")->text(), u"Instalar arquivos do sistema"_s);
        QVERIFY(find<QLabel>(u"portalFilesCommand"_s)->isVisibleTo(d));   // the copyable command stays as the alternative
        const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        QVERIFY(seen.seen);
        // the confirmation: plain text, lists exactly the two files, says they are inert, says what the password window shows and that it does not
        // prove who asked, says the files are for every user of the machine and where they point, Cancel is the default
        QVERIFY2(seen.formats.size() == 2 && seen.formats.at(0) == int(Qt::PlainText) && seen.formats.at(1) == int(Qt::PlainText), "plain text");
        QVERIFY2(seen.info.contains(u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s) && seen.info.contains(u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s), qPrintable(seen.info));
        QCOMPARE(seen.info.count(u"/usr/share/"_s), 2);
        QVERIFY2(seen.text.contains(u"inertes"_s) && seen.text.contains(u"não ligam nada sozinhos"_s) && seen.text.contains(u"clicar em Ativar"_s), qPrintable(seen.text));
        QVERIFY2(seen.text.contains(u"# ExplorerQt: install the portal files"_s) && seen.text.contains(u"não prova quem o pediu"_s) && seen.text.contains(u"só depois de clicar em Instalar aqui"_s), qPrintable(seen.text));
        QVERIFY2(seen.info.contains(u"valem para todos os usuários deste computador"_s) && seen.info.contains(u"apontam para esta instalação, em "_s + rig.sb.prefix), qPrintable(seen.info));
        QCOMPARE(seen.defaultButton, u"Cancelar"_s);
        QVERIFY2(seen.info.contains(rig.sb.prefix + u"/libexec/explorerqt-portal"_s), qPrintable(seen.info));
        const QString result = waitForResult();
        QVERIFY2(result.startsWith(u"Concluído: os arquivos do sistema foram instalados"_s), qPrintable(result));
        QVERIFY(result.contains(u"Nada foi ligado"_s));
        // ONE pkexec, ONE password
        QCOMPARE(rig.stub.calls(), 1);
        const QStringList argv = rig.stub.argv();
        // the exact argv: pkexec's option, the system shell, the constant script, its name, and the ONE datum of the user: the prefix
        QCOMPARE(argv, (QStringList{u"--disable-internal-agent"_s, u"/usr/bin/sh"_s, u"-c"_s, QString::fromLatin1(Elev::kInstallScript), u"explorerqt-system-files"_s, rig.sb.prefix}));
        QCOMPARE(argv.size(), 6);
        QVERIFY(!argv.at(3).contains(rig.sb.prefix) && !argv.at(3).contains(QDir::homePath()));   // nothing interpolated
        for(int i = 0; i < argv.size(); ++i) {   // the script (index 3) carries the models' comments, which name ~/.local/opt: look at the others
            if(i != 3) QVERIFY2(!argv.at(i).contains(u".local/opt"_s) && !argv.at(i).contains(u"portal-system-files.sh"_s) && !argv.at(i).contains(u"explorerqt-portal-"_s), qPrintable(argv.at(i)));
        }
        // the polkit window shows the first 38 and last 37 characters of `<program> <args...>`: the first ones name the action
        const QString commandLine = u"/usr/bin/sh -c "_s + argv.at(3);
        QVERIFY2(commandLine.left(38).contains(u"# ExplorerQt: install"_s), qPrintable(commandLine.left(38)));
        QVERIFY(argv.at(3).startsWith(u"# ExplorerQt: install the portal files\n"_s));
        const QRegularExpression programs(u"/usr/bin/[a-z]+"_s);
        QStringList seenPrograms;
        for(auto it = programs.globalMatch(argv.at(3)); it.hasNext();) seenPrograms << it.next().captured();
        seenPrograms.removeDuplicates();
        for(const QString& p : std::as_const(seenPrograms)) QVERIFY2(allowedPrograms().split(u' ').contains(p), qPrintable(p));
        QVERIFY(seenPrograms.contains(u"/usr/bin/install"_s));
        QStringList dests;
        for(auto it = QRegularExpression(u"/usr/share/[A-Za-z0-9_./-]+"_s).globalMatch(argv.at(3)); it.hasNext();) dests << it.next().captured();
        QCOMPARE(dests, (QStringList{u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s, u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s}));
        // no temporary directory of the app (the app writes nothing to hand to root)
        QCOMPARE(workDirs(), workBefore);
        // what root generated is byte for byte the repository's model (the service with the prefix filled in)
        const QByteArray portalModel = readFile(kSrc + u"/packaging/portal/explorerqt.portal"_s);
        QByteArray serviceModel = readFile(kSrc + u"/packaging/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s);
        serviceModel.replace("@PREFIX@", rig.sb.prefix.toUtf8());
        QCOMPARE(readFile(rig.portalDest()), portalModel);
        QCOMPARE(readFile(rig.serviceDest()), serviceModel);
        QVERIFY(serviceModel.contains(QByteArray(QByteArray("\nExec=") + rig.sb.prefix.toUtf8() + QByteArray("/libexec/explorerqt-portal --backend\n"))));
        // the page read its state again by itself: no reopening
        QCOMPARE(labelText(u"portalStatusFiles"_s), u"instalados"_s);
        QCOMPARE(labelText(u"portalStatusBackend"_s), u"encontrado"_s);
        QVERIFY(!buttonShown("portalInstallSystem") && buttonShown("portalRemoveSystem"));
        QVERIFY(button("portalToggle")->isEnabled() && button("portalToggle")->text() == u"Ativar"_s);
        QCOMPARE(labelText(u"portalStatusState"_s), u"desativado"_s);   // installing did NOT turn the option on
        QVERIFY(!QFileInfo::exists(rig.sb.userConf()));
        QVERIFY(!find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));   // and nothing asked for a restart: nothing was restarted
        // the only differences are the two files at their destinations (inside the sandbox root); the installed copy and the home are untouched
        QCOMPARE(fileDifference(rootBefore, snapshot(rig.sb.root)), (QStringList{u"usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s, u"usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s}));
        QCOMPARE(difference(prefixBefore, snapshot(rig.sb.prefix)), QStringList());
        QCOMPARE(difference(homeBefore, snapshot(home_.path())), QStringList());
        QCOMPARE(QFile::permissions(rig.portalDest()) & QFile::WriteGroup, QFileDevice::Permissions());   // 0644
        // Ativar is still one click of the user, and the restart warning appears only then
        QVERIFY(!clickToggle().seen);
        QCOMPARE(Opt::status(rig.sb.dirs).mode, Opt::Mode::Enabled);
        QVERIFY(find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));
        QCOMPARE(rig.stub.calls(), 1);
    }

    // (c) Cancel in the confirmation: pkexec is never called, nothing is left behind
    void cancellingTheConfirmationNeverCallsPkexec() {
        Rig rig;
        const auto rootBefore = snapshot(rig.sb.root);
        const QStringList workBefore = workDirs();
        auto* d = open(rig.env());
        QVERIFY(d);
        for(const QString& answer : {u"Cancelar"_s, u"(close)"_s}) {   // the button, and Esc / X (no button named so)
            const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, answer);
            QVERIFY(seen.seen);
            QCOMPARE(rig.stub.calls(), 0);
            QVERIFY2(find<QLabel>(u"portalElevateState"_s)->text().startsWith(u"Cancelado: nada foi alterado."_s), qPrintable(find<QLabel>(u"portalElevateState"_s)->text()));
            QVERIFY(button("portalInstallSystem")->isEnabled());   // can try again
        }
        QCOMPARE(workDirs(), workBefore);   // not even a temporary directory was made before the answer
        QCOMPARE(difference(rootBefore, snapshot(rig.sb.root)), QStringList());
    }
    void enterOnTheConfirmationIsCancelAndNeverStartsThePasswordWindow() {
        Rig rig;
        auto* d = open(rig.env());
        QVERIFY(d);
        onBox_ = [](ExplorerMessageBox* box) { QTest::keyClick(box->focusWidget() ? box->focusWidget() : box, Qt::Key_Return); };
        const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"(none)"_s);
        onBox_ = nullptr;
        QVERIFY(seen.seen);
        QCOMPARE(seen.defaultButton, u"Cancelar"_s);
        QCOMPARE(rig.stub.calls(), 0);
    }

    // (d) double click: one call; buttons off while it runs; Cancel of the request; no process left
    void aDoubleClickCallsPkexecOnceAndTheButtonsAreOffWhileItRuns() {
        Rig rig(false, u"sleep"_s);
        auto* d = open(rig.env());
        QVERIFY(d);
        onBox_ = [&](ExplorerMessageBox*) { button("portalInstallSystem")->click(); button("portalInstallSystem")->click(); };   // clicks while the box is open
        const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); QTest::mouseDClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        onBox_ = nullptr;
        QVERIFY(seen.seen);
        QTRY_COMPARE(rig.stub.calls(), 1);
        QVERIFY(!button("portalInstallSystem")->isEnabled());
        QVERIFY(!button("portalRemoveSystem")->isEnabled());
        QVERIFY(!button("portalToggle")->isEnabled());
        QVERIFY(buttonShown("portalElevateCancel") && button("portalElevateCancel")->isEnabled());
        QVERIFY(find<QLabel>(u"portalElevateState"_s)->text().contains(u"Instalando os arquivos do sistema"_s));
        // even if a button were forced on (a bug), the slot refuses a second run
        button("portalInstallSystem")->setEnabled(true);
        const BoxSeen second = withButton([&] { button("portalInstallSystem")->click(); button("portalInstallSystem")->click(); QTest::qWait(400); }, u"Cancelar"_s);
        QVERIFY2(!second.seen, "a second click opened a second confirmation while the first action runs");
        QCOMPARE(rig.stub.calls(), 1);
        // the request is cancelled by the user: pkexec stops, the page says so, the buttons come back
        QTest::mouseClick(button("portalElevateCancel"), Qt::LeftButton);
        const QString result = waitForResult();
        QVERIFY2(result.startsWith(u"Cancelado: o pedido foi interrompido"_s), qPrintable(result));
        QVERIFY(button("portalInstallSystem")->isEnabled());
        QVERIFY(!buttonShown("portalElevateCancel"));
        QCOMPARE(rig.stub.calls(), 1);
        const pid_t pid = rig.stub.recorded(u"pid"_s).trimmed().toInt();
        QTRY_VERIFY(::kill(pid, 0) != 0);   // the process is gone
        QCOMPARE(workDirs(), QStringList());
    }
    // closing the page (the dialog) while pkexec runs: nothing waits for the process, nothing is left pointing at the dead page
    // (a) before the password pkexec is the user's own: the page asks it to stop (SIGTERM) and lets it go
    void closingThePageWhileItRunsAsksPkexecToStopWithoutWaiting() {
        Rig rig(false, u"sleep"_s);
        auto* d = open(rig.env());
        QVERIFY(d);
        withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        QTRY_COMPARE(rig.stub.calls(), 1);
        const pid_t pid = rig.stub.recorded(u"pid"_s).trimmed().toInt();
        QVERIFY(pid > 1 && ::kill(pid, 0) == 0);   // it is running
        QElapsedTimer t; t.start();
        closeDialog();
        QVERIFY2(t.elapsed() < 400, qPrintable(u"closing took %1 ms"_s.arg(t.elapsed())));
        QTRY_VERIFY(::kill(pid, 0) != 0);
        QTRY_COMPARE_WITH_TIMEOUT(Elev::releasedJobsPending(), 0, 5000);
        QTest::qWait(100);   // a late signal of the dead job must not reach a deleted page
    }
    // (b) after the password the child is root's: it ignores what the user sends. The page closes at once, the process goes on, the event loop never
    // stops, and the released QProcess is deleted when the child ends (no crash, nothing leaked: the ctest runs may be under an LSan build)
    void closingThePageNeverBlocksEvenWhenThePasswordWasAlreadyGiven() {
        for(bool signalWorks : {true, false}) {
            Rig rig(false, u"stubborn2"_s);
            Elev::setEscalationForTesting(300);
            if(!signalWorks) Elev::setSignalFunctionForTesting([](long, int) { errno = EPERM; return -1; });   // what kill() answers for a root-owned process
            auto* d = open(rig.env());
            QVERIFY(d);
            withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
            QTRY_COMPARE(rig.stub.calls(), 1);
            const pid_t pid = rig.stub.recorded(u"pid"_s).trimmed().toInt();
            QVERIFY(pid > 1 && ::kill(pid, 0) == 0);
            // a heartbeat that must never stall while the page closes and the released process is waited for
            QElapsedTimer sinceBeat; sinceBeat.start();
            qint64 maxGap = 0;
            QTimer beat; beat.setInterval(10);
            connect(&beat, &QTimer::timeout, &beat, [&] { maxGap = std::max(maxGap, sinceBeat.restart()); });
            beat.start();
            QElapsedTimer t; t.start();
            closeDialog();
            const qint64 closing = t.elapsed();
            QVERIFY2(closing < 400, qPrintable(u"signalWorks=%1: closing took %2 ms"_s.arg(signalWorks).arg(closing)));
            QCOMPARE(Elev::releasedJobsPending(), 1);
            if(!signalWorks) { QTest::qWait(500); QVERIFY(::kill(pid, 0) == 0); }   // nothing could stop it: it is still there
            QTRY_COMPARE_WITH_TIMEOUT(Elev::releasedJobsPending(), 0, 8000);       // ended by itself (or by the late SIGKILL): the QProcess went away
            QVERIFY2(maxGap < 400, qPrintable(u"signalWorks=%1: the event loop stalled for %2 ms"_s.arg(signalWorks).arg(maxGap)));
            Elev::setSignalFunctionForTesting(nullptr);
            Elev::setEscalationForTesting(0);
            QTest::qWait(50);
        }
    }

    // The user's "Cancelar o pedido" promises a cancellation only when the signal was delivered. After the password the child is root's: kill() says
    // EPERM; the page must NOT claim to have cancelled, must free the buttons at once and must not wait for the process.
    void cancellingARequestThatCannotBeSignalledSaysSoAndFreesThePage() {
        Rig rig(false, u"stubborn2"_s);
        Elev::setSignalFunctionForTesting([](long, int) { errno = EPERM; return -1; });
        auto* d = open(rig.env());
        QVERIFY(d);
        withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        QTRY_COMPARE(rig.stub.calls(), 1);
        QVERIFY(buttonShown("portalElevateCancel") && !button("portalInstallSystem")->isEnabled());
        const pid_t pid = rig.stub.recorded(u"pid"_s).trimmed().toInt();
        QElapsedTimer t; t.start();
        QTest::mouseClick(button("portalElevateCancel"), Qt::LeftButton);
        const QString result = waitForResult();
        QVERIFY2(t.elapsed() < 1500, qPrintable(u"%1 ms"_s.arg(t.elapsed())));
        QVERIFY2(result.startsWith(u"O pedido ainda pode estar em andamento"_s) && result.contains(u"reabra a página"_s), qPrintable(result));
        QVERIFY2(!result.startsWith(u"Cancelado"_s), "it promised a cancellation it could not make");
        QVERIFY(button("portalInstallSystem")->isEnabled() && !buttonShown("portalElevateCancel"));   // the page is free
        QVERIFY(::kill(pid, 0) == 0);   // and the request is still there
        QTRY_COMPARE_WITH_TIMEOUT(Elev::releasedJobsPending(), 0, 8000);   // it ended by itself and its QProcess went away
    }
    // The limit of 10 minutes ALWAYS frees the page, even if the process cannot be killed.
    void theTimeLimitAlwaysFreesThePage() {
        for(bool signalWorks : {true, false}) {
            Rig rig(false, signalWorks ? u"sleep"_s : u"stubborn2"_s);
            Elev::setMaxWaitForTesting(300);
            Elev::setEscalationForTesting(300);
            if(!signalWorks) Elev::setSignalFunctionForTesting([](long, int) { errno = EPERM; return -1; });
            auto* d = open(rig.env());
            QVERIFY(d);
            withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
            QTRY_COMPARE(rig.stub.calls(), 1);
            const QString result = waitForResult();
            if(signalWorks) QVERIFY2(result.startsWith(u"Cancelado: ninguém respondeu à janela de senha a tempo."_s), qPrintable(result));
            else QVERIFY2(result.startsWith(u"O pedido ainda pode estar em andamento"_s), qPrintable(result));
            QVERIFY2(button("portalInstallSystem")->isEnabled() && !buttonShown("portalElevateCancel"), qPrintable(u"signalWorks=%1: the page stays busy"_s.arg(signalWorks)));
            QTRY_COMPARE_WITH_TIMEOUT(Elev::releasedJobsPending(), 0, 8000);
            Elev::setSignalFunctionForTesting(nullptr);
            Elev::setMaxWaitForTesting(0);
            Elev::setEscalationForTesting(0);
            closeDialog();
        }
    }
    // a TERM that is ignored is followed by KILL, and a KILL that fails lets the page go (nothing waits for a process that cannot be stopped)
    void aRequestThatIgnoresTermIsKilledAndOneThatCannotBeKilledIsLetGo() {
        Rig rig(false, u"stubborn5"_s);
        Elev::setEscalationForTesting(300);
        auto* d = open(rig.env());
        QVERIFY(d);
        withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        QTRY_COMPARE(rig.stub.calls(), 1);
        const pid_t pid = rig.stub.recorded(u"pid"_s).trimmed().toInt();
        QTest::mouseClick(button("portalElevateCancel"), Qt::LeftButton);
        const QString result = waitForResult();
        QVERIFY2(result.startsWith(u"Cancelado: o pedido foi interrompido"_s), qPrintable(result));   // TERM ignored, KILL worked
        QTRY_VERIFY(::kill(pid, 0) != 0);
    }

    // a copy installed below /tmp (or any folder the root script refuses) is not offered an install: the page says why, in the same words as the rule
    void aPrefixBelowTmpIsNotOfferedAndTheTextSaysWhy() {
        Rig rig;
        QTemporaryDir tmpCopy{u"/tmp/pp-XXXXXX"_s};
        QVERIFY(tmpCopy.isValid());
        addInstalledCopy(tmpCopy.path() + u"/app"_s);
        auto env = rig.env();
        env.appDir = tmpCopy.path() + u"/app/libexec"_s;
        auto* d = open(env);
        QVERIFY(d);
        QVERIFY(!buttonShown("portalInstallSystem"));
        QVERIFY2(labelText(u"portalFilesText"_s).contains(u"fora de pastas temporárias"_s), qPrintable(labelText(u"portalFilesText"_s)));
        button("portalInstallSystem")->click();
        QCOMPARE(rig.stub.calls(), 0);
        QVERIFY(find<QLabel>(u"portalFilesCommand"_s)->isVisibleTo(d));   // the copyable command (sudo, the user's own decision) stays
    }
    // files of ours that point to a program that is gone (an old prefix) are offered a new install, and the install rewrites them
    void aStaleServiceOfOursIsOfferedAndRewritten() {
        Rig rig(true);
        writeFile(rig.serviceDest(), Elev::expectedService(u"/old/prefix"_s));
        auto* d = open(rig.env());
        QVERIFY(d);
        QVERIFY(buttonShown("portalInstallSystem"));
        withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        const QString result = waitForResult();
        QVERIFY2(result.startsWith(u"Concluído: os arquivos do sistema foram instalados"_s), qPrintable(result));
        QCOMPARE(readFile(rig.serviceDest()), Elev::expectedService(rig.sb.prefix));
        QCOMPARE(rig.stub.calls(), 1);
    }
    // the box may stay open for minutes: after the answer the files are read AGAIN and a changed situation never reaches the password window
    void theFilesAreReadAgainAfterTheConfirmationBeforeAskingForThePassword() {
        {   // install: somebody else's file appears at a destination while the box is open
            Rig rig;
            auto* d = open(rig.env());
            QVERIFY(d);
            onBox_ = [&](ExplorerMessageBox*) { writeFile(rig.serviceDest(), "[D-BUS Service]\nName=other\nExec=/bin/true\n"); };
            withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
            onBox_ = nullptr;
            QCOMPARE(rig.stub.calls(), 0);
            QVERIFY2(labelText(u"portalElevateState"_s).startsWith(u"Falhou: a instalação não pode ser feita agora"_s), qPrintable(labelText(u"portalElevateState"_s)));
            QCOMPARE(readFile(rig.serviceDest()), QByteArray("[D-BUS Service]\nName=other\nExec=/bin/true\n"));
            closeDialog();
        }
        {   // remove: one of the files stops being ours while the box is open
            Rig rig(true);
            auto* d = open(rig.env());
            QVERIFY(d);
            onBox_ = [&](ExplorerMessageBox*) { writeFile(rig.portalDest(), "[portal]\nDBusName=other\n"); };
            withButton([&] { QTest::mouseClick(button("portalRemoveSystem"), Qt::LeftButton); }, u"Remover"_s);
            onBox_ = nullptr;
            QCOMPARE(rig.stub.calls(), 0);
            QVERIFY2(labelText(u"portalElevateState"_s).startsWith(u"Falhou: os arquivos do sistema não podem ser removidos daqui"_s), qPrintable(labelText(u"portalElevateState"_s)));
            QVERIFY(QFileInfo::exists(rig.portalDest()) && QFileInfo::exists(rig.serviceDest()));
            closeDialog();
        }
    }

    // (d) the exit codes of pkexec and the page's words
    void theExitCodesOfPkexecEachHaveTheirOwnMessage() {
        struct Case { QString mode; QString starts; bool command; };
        const QList<Case> cases = {
            {u"rc126"_s, u"Cancelado: a senha não foi dada ou o sistema não autorizou. Nada foi alterado."_s, false},
            {u"rc127"_s, u"Falhou: o sistema não abriu a janela de senha"_s, true},
            {u"rc5"_s, u"Falhou (código 5)."_s, true},
        };
        for(const Case& c : cases) {
            Rig rig(false, c.mode);
            const auto rootBefore = snapshot(rig.sb.root);
            auto* d = open(rig.env());
            QVERIFY(d);
            withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(c.starts), qPrintable(c.mode + u": "_s + result));
            QCOMPARE(rig.stub.calls(), 1);
            QCOMPARE(difference(rootBefore, snapshot(rig.sb.root)), QStringList());
            QVERIFY(button("portalInstallSystem")->isEnabled() && buttonShown("portalInstallSystem"));   // can try again
            QVERIFY(button("portalToggle")->isEnabled() == false);   // still no files
            QVERIFY(find<QLabel>(u"portalFilesCommand"_s)->isVisibleTo(d));   // the copyable command is there in every case
            if(c.mode == u"rc127"_s) QVERIFY(result.contains(u"Use o comando abaixo no terminal"_s));
            if(c.mode == u"rc5"_s) QVERIFY2(result.contains(u"estado acima"_s), qPrintable(result));
            QCOMPARE(workDirs(), QStringList());
            closeDialog();
        }
    }
    void aMissingPkexecKeepsOnlyTheCopyableCommand() {
        Rig rig;
        auto env = rig.env();
        env.elevator = rig.sb.tmp.path() + u"/does-not-exist/pkexec"_s;
        auto* d = open(env);
        QVERIFY(d);
        QVERIFY(!buttonShown("portalInstallSystem") && !buttonShown("portalRemoveSystem"));
        QVERIFY(find<QLabel>(u"portalFilesCommand"_s)->isVisibleTo(d));
        QVERIFY(find<QPushButton>(u"portalFilesCopy"_s)->isVisibleTo(d));
        QVERIFY2(labelText(u"portalFilesText"_s).contains(u"pkexec"_s), qPrintable(labelText(u"portalFilesText"_s)));
        // a forced click does nothing
        button("portalInstallSystem")->click();
        QCOMPARE(rig.stub.calls(), 0);
    }

    // (a) a hostile prefix is refused BEFORE anything is elevated: the rule is the script's rule, in both places
    void aHostilePrefixIsRefusedBeforeAskingAnything() {
        const QStringList hostile = {u"/tmp/x"_s, u"/var/tmp/x"_s, u"/run/user/1000/x"_s, u"/dev/shm/x"_s, u"/proc/self/x"_s, u"/sys/x"_s, u"/tmp"_s, u"/a//b"_s, u"/a/./b"_s, u"/a/."_s,
                                     QString(u"/"_s + QString(300, u'a')), u"/opt/a\r"_s, u"/opt/a\u202ex"_s, u"/opt/a b"_s, u"/opt/../etc"_s, u"/opt/a'b"_s, u"/opt/a\"b"_s, u"/opt/a\nb"_s, u"/opt/a\u202e" u"b"_s, u"/opt/a$b"_s, u"/opt/a;b"_s,
                                     u"/opt/a%b"_s, u"/opt/a`b`"_s, u"/opt/a\tb"_s, u"relative/x"_s, QString(), u"/opt/a\\b"_s, u"/opt/é"_s, u"/opt/a\nExec=/x"_s};
        for(const QString& prefix : hostile) {
            QVERIFY2(!Elev::prefixIsValid(prefix), qPrintable(prefix));
        }
        for(const QString& ok : {u"/opt/explorerqt"_s, u"/home/u/.local/opt/explorerqt/current"_s, u"/a_b.c-d/x"_s, u"/opt/explorerqt/"_s, u"/tmpfoo/x"_s, u"/home/u/tmp/x"_s, u"/runner/x"_s, QString(u"/"_s + QString(199, u'a'))})
            QVERIFY2(Elev::prefixIsValid(ok), qPrintable(ok));
        // the page: a copy whose own folder has such a name offers no install and never reaches pkexec, even from a forced click
        for(const QString& name : {u"with space"_s, u"a'b"_s, u"a\nb"_s, u"rlo\u202e" u"x"_s, u"dots..x"_s}) {
            Rig rig;
            const QString prefix = rig.sb.tmp.path() + u"/"_s + name;
            addInstalledCopy(prefix);
            auto env = rig.env();
            env.appDir = prefix + u"/libexec"_s;
            auto* d = open(env);
            QVERIFY2(d, qPrintable(name));
            QVERIFY2(!buttonShown("portalInstallSystem"), qPrintable(name));
            button("portalInstallSystem")->click();
            QCOMPARE(rig.stub.calls(), 0);
            QVERIFY2(labelText(u"portalFilesText"_s).contains(u"caracteres"_s), qPrintable(labelText(u"portalFilesText"_s)));
            closeDialog();
        }
    }
    // The files root writes are GENERATED by the constant script from templates embedded in it. They must be byte for byte the models of the
    // repository (packaging/portal/): the script is extracted (Elev::kInstallScript), run with `sh` against a sandbox root and compared; if a model
    // changes and the script is not updated, this breaks. Root also leaves no temporary directory behind.
    void theRootScriptWritesByteForByteWhatTheRepositoryModelsSay() {
        const QByteArray portalModel = readFile(kSrc + u"/packaging/portal/explorerqt.portal"_s);
        const QByteArray serviceTemplate = readFile(kSrc + u"/packaging/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s);
        QVERIFY(!portalModel.isEmpty() && serviceTemplate.contains("@PREFIX@"));
        // the embedded copies the app uses to recognise its own files
        QCOMPARE(Elev::expectedPortal(), portalModel);
        for(const QString& prefix : {u"/opt/explorerqt"_s, u"/home/u/.local/opt/explorerqt/current"_s, u"/a_b.c-d/x"_s, u"/tmpfoo/x"_s}) {
            QByteArray service = serviceTemplate;
            service.replace("@PREFIX@", prefix.toUtf8());
            QCOMPARE(Elev::expectedService(prefix), service);
            QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
            QVERIFY(t.isValid());
            QDir().mkpath(t.path() + u"/sys"_s); QDir().mkpath(t.path() + u"/tmp"_s); QDir().mkpath(t.path() + u"/dpkg"_s);
            const QString script = sandboxedScript(Elev::kInstallScript, t.path() + u"/sys"_s, t.path() + u"/dpkg"_s);
            QCOMPARE(runSh(script, {prefix}, t.path() + u"/tmp"_s), 0);
            const QString portalPath = t.path() + u"/sys/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s;
            const QString servicePath = t.path() + u"/sys/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s;
            QCOMPARE(readFile(portalPath), portalModel);
            QCOMPARE(readFile(servicePath), service);
            QCOMPARE(QFileInfo(portalPath).permissions() & (QFile::WriteGroup | QFile::WriteOther), QFileDevice::Permissions());
            QVERIFY(QFileInfo(portalPath).permissions() & QFile::ReadOther);
            QCOMPARE(QDir(t.path() + u"/tmp"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList());   // root's private directory is gone
            // running it again over its own files is an update, not a refusal
            QCOMPARE(runSh(script, {prefix}, t.path() + u"/tmp"_s), 0);
            QCOMPARE(readFile(servicePath), service);
        }
        // the template has nothing the unquoted here-document of the script would expand or eat
        QVERIFY(!serviceTemplate.contains('$') && !serviceTemplate.contains('`') && !serviceTemplate.contains('\\') && !serviceTemplate.contains('\r'));
        QVERIFY(!portalModel.contains('\r'));
    }

    // Root reads NOTHING the user controls: the script takes ONE argument. The old shape (two source files and the prefix) is refused before any
    // file is opened; a FIFO as an "argument" never blocks it (a root `install` of a FIFO would hang for ever), and extra arguments change nothing.
    void theRootScriptTakesOnlyThePrefixAndNeverOpensAFileOfTheUser() {
        QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
        QVERIFY(t.isValid());
        const QString sys = t.path() + u"/sys"_s, tmp = t.path() + u"/tmp"_s, dpkg = t.path() + u"/dpkg"_s;
        QDir().mkpath(sys); QDir().mkpath(tmp); QDir().mkpath(dpkg);
        const QString fifo = t.path() + u"/fifo"_s, secret = t.path() + u"/secret"_s, link = t.path() + u"/link"_s;
        QVERIFY(::mkfifo(QFile::encodeName(fifo).constData(), 0600) == 0);
        QVERIFY(writeFile(secret, "Installed by ExplorerQt\nroot-only\n"));
        QVERIFY(QFile::link(secret, link));
        const QString script = sandboxedScript(Elev::kInstallScript, sys, dpkg);
        const QString prefix = u"/opt/explorerqt"_s;
        QElapsedTimer timer; timer.start();
        for(const QStringList& args : {QStringList{fifo, fifo, prefix}, QStringList{secret, link, prefix}, QStringList{prefix, fifo}, QStringList{prefix, prefix}, QStringList{}}) {
            QCOMPARE(runSh(script, args, tmp, 5000), 2);
            QCOMPARE(QDir(sys).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList());
        }
        QVERIFY2(timer.elapsed() < 4000, "a FIFO argument blocked the script");
        QCOMPARE(readFile(secret), QByteArray("Installed by ExplorerQt\nroot-only\n"));
        // the removal script takes no argument at all
        const QString rm = sandboxedScript(Elev::kRemoveScript, sys, dpkg);
        QCOMPARE(runSh(rm, {fifo}, tmp, 5000), 2);
        QCOMPARE(runSh(rm, {prefix, fifo}, tmp, 5000), 2);
        // the elevated argv of the app: exactly ONE datum of the user (the prefix) for the install, none for the removal
        const QStringList install = Elev::installProgramArguments(u"/opt/explorerqt/"_s), remove = Elev::removeProgramArguments();
        QCOMPARE(install, (QStringList{u"/usr/bin/sh"_s, u"-c"_s, QString::fromLatin1(Elev::kInstallScript), u"explorerqt-system-files"_s, u"/opt/explorerqt"_s}));
        QCOMPARE(remove, (QStringList{u"/usr/bin/sh"_s, u"-c"_s, QString::fromLatin1(Elev::kRemoveScript), u"explorerqt-system-files"_s}));
        // the first characters of the command line name the action (polkit shows the first 38 and the last 37)
        QVERIFY(QString(u"/usr/bin/sh -c "_s + install.at(2)).left(38).contains(u"# ExplorerQt: install"_s));
        QVERIFY(QString(u"/usr/bin/sh -c "_s + remove.at(2)).left(38).contains(u"# ExplorerQt: remove"_s));
    }

    // root re-checks the two fixed destinations itself: somebody else's file, a link, a directory, a file of the .deb: refused (exit 3), NOTHING written
    // (not even the other, good, destination)
    void theRootScriptRefusesADestinationThatIsNotOurs() {
        struct Case { QString name; std::function<void(const QString& portal, const QString& service, const QString& dpkg, const QString& canary)> make; };
        const QString serviceName = u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s, portalName = u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s;
        const QList<Case> cases = {
            {u"foreign service (no marker)"_s, [](const QString&, const QString& s, const QString&, const QString&) { writeFile(s, "[D-BUS Service]\nName=other\nExec=/bin/true\n"); }},
            {u"foreign portal (no marker)"_s, [](const QString& p, const QString&, const QString&, const QString&) { writeFile(p, "[portal]\nDBusName=other\n"); }},
            {u"service is a link to a secret"_s, [](const QString&, const QString& s, const QString&, const QString& canary) { QFile::link(canary, s); }},
            {u"portal is a link to a secret"_s, [](const QString& p, const QString&, const QString&, const QString& canary) { QFile::link(canary, p); }},
            {u"service is a dangling link"_s, [](const QString&, const QString& s, const QString&, const QString&) { QFile::link(u"/nonexistent/nowhere"_s, s); }},
            {u"service is a directory"_s, [](const QString&, const QString& s, const QString&, const QString&) { QDir().mkpath(s); }},
            {u"portal listed by the package"_s, [](const QString& p, const QString&, const QString& dpkg, const QString&) {
                 writeFile(p, "# Installed by ExplorerQt\n[portal]\n"); writeFile(dpkg + u"/explorerqt.list"_s, (u"/opt\n"_s + p + u"\n"_s).toUtf8()); }},
            {u"service listed by a multiarch package list"_s, [](const QString&, const QString& s, const QString& dpkg, const QString&) {
                 writeFile(s, "# Installed by ExplorerQt\n[D-BUS Service]\n"); writeFile(dpkg + u"/explorerqt:amd64.list"_s, (s + u"\n"_s).toUtf8()); }},
        };
        for(const Case& c : cases) {
            QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
            QVERIFY(t.isValid());
            const QString sys = t.path() + u"/sys"_s, tmp = t.path() + u"/tmp"_s, dpkg = t.path() + u"/dpkg"_s, canary = t.path() + u"/canary"_s;
            QDir().mkpath(tmp); QDir().mkpath(dpkg);
            QVERIFY(writeFile(canary, "root-only-canary-text\nInstalled by ExplorerQt\n"));
            const QString portal = sys + portalName, service = sys + serviceName;
            QDir().mkpath(QFileInfo(portal).absolutePath()); QDir().mkpath(QFileInfo(service).absolutePath());
            c.make(portal, service, dpkg, canary);
            const auto before = snapshot(t.path());
            QCOMPARE(runSh(sandboxedScript(Elev::kInstallScript, sys, dpkg), {u"/opt/explorerqt"_s}, tmp), Elev::kRefused);
            QVERIFY2(difference(before, snapshot(t.path())).isEmpty(), qPrintable(c.name + u": "_s + difference(before, snapshot(t.path())).join(u' ')));
            QCOMPARE(readFile(canary), QByteArray("root-only-canary-text\nInstalled by ExplorerQt\n"));
            QCOMPARE(QDir(tmp).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList());
        }
    }

    // after the confirmation (the page already decided) a destination turned into somebody else's file is still refused by root; the page says so
    void aDestinationSwappedAfterTheConfirmationIsRefusedByRoot() {
        struct Swap { QString name; QString script; };
        QTemporaryDir canaryDir{sandboxBase() + u"/pp-XXXXXX"_s};
        const QString canary = canaryDir.path() + u"/secret"_s;
        QVERIFY(writeFile(canary, "root-only-canary-text\nInstalled by ExplorerQt\n"));   // even WITH the marker: a link is never followed
        const QString svc = u"$SYSROOT/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s, por = u"$SYSROOT/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s;
        const QList<Swap> swaps = {
            {u"service -> link to a secret"_s, u"mkdir -p \"$(dirname "_s + svc + u")\"; ln -s '"_s + canary + u"' "_s + svc + u"\n"_s},
            {u"portal -> link to a secret"_s, u"mkdir -p \"$(dirname "_s + por + u")\"; ln -s '"_s + canary + u"' "_s + por + u"\n"_s},
            {u"service -> somebody else's file"_s, u"mkdir -p \"$(dirname "_s + svc + u")\"; printf '[D-BUS Service]\\nName=other\\nExec=/bin/true\\n' > "_s + svc + u"\n"_s},
            {u"portal -> a file of the package"_s, u"mkdir -p \"$(dirname "_s + por + u")\"; printf '# Installed by ExplorerQt\\n' > "_s + por + u"; printf '%s\\n' "_s + por + u" > \"$DPKG/explorerqt.list\"\n"_s},
        };
        for(const Swap& sw : swaps) {
            Rig rig;
            rig.stub.setSwap(sw.script);
            auto* d = open(rig.env());
            QVERIFY(d);
            withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"Falhou: por segurança o administrador não gravou nada"_s), qPrintable(sw.name + u": "_s + result));
            QCOMPARE(readFile(canary), QByteArray("root-only-canary-text\nInstalled by ExplorerQt\n"));
            const bool portalIsOurs = QFileInfo(rig.portalDest()).isFile() && readFile(rig.portalDest()) == Elev::expectedPortal();
            const bool serviceIsOurs = QFileInfo(rig.serviceDest()).isFile() && readFile(rig.serviceDest()) == Elev::expectedService(rig.sb.prefix);
            QVERIFY2(!portalIsOurs && !serviceIsOurs, qPrintable(sw.name));   // neither of the two was written
            closeDialog();
        }
    }

    // the prefix rule is ONE rule, in the app and in the shell of root
    void theRootScriptAndTheAppAgreeOnWhatAPrefixIs() {
        QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
        const QString root = t.path() + u"/sys"_s, dpkg = t.path() + u"/dpkg"_s;
        QDir().mkpath(root); QDir().mkpath(dpkg);
        const QString script = sandboxedScript(Elev::kInstallScript, root, dpkg);
        const QString portalPath = root + u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s;
        const QStringList prefixes = {u"/opt/explorerqt"_s, u"/home/u/.local/opt/explorerqt/current"_s, u"/a_b.c-d/x"_s, u"/opt/a b"_s, u"/opt/../etc"_s, u"/opt/a'b"_s,
                                      u"/opt/a\nb"_s, u"/opt/a\u202e" u"b"_s, u"/opt/a$b"_s, u"/opt/a;b"_s, u"rel/x"_s, u"/opt/a\tb"_s, u"/opt/é"_s, u"/a/b/"_s,
                                      u"/opt/a\rb"_s, u"/opt/a\u2066" u"b"_s, u"/opt/a\u200b" u"b"_s, u"/tmp/x"_s, u"/tmp"_s, u"/var/tmp/x"_s, u"/run/x"_s, u"/dev/shm/x"_s, u"/proc/1/x"_s,
                                      u"/sys/x"_s, u"/tmpfoo/x"_s, u"/home/pedro/tmp/x"_s, u"/runner/x"_s, u"/a//b"_s, u"/a/./b"_s, u"/a/."_s, u"/a/.b"_s, u"/a/b."_s, u"/-x"_s, u"/"_s,
                                      QString(u"/"_s + QString(199, u'a')), QString(u"/"_s + QString(200, u'a')), u"/*"_s, u"/a?"_s, u"/a[b]"_s, u"/a~"_s, u"/a%s"_s, u"/a|b"_s, u"/a&b"_s, u"/a<b"_s, u"/a\\b"_s, QString()};
        int accepted = 0;
        for(const QString& prefix : prefixes) {
            const QStringList args = Elev::installProgramArguments(prefix);
            const int rc = runSh(script, {args.last()}, QString(), 5000);
            QVERIFY2((rc == 0) == Elev::prefixIsValid(prefix) && (Elev::prefixIsValid(prefix) || rc == 2), qPrintable(prefix.left(40) + u" rc=%1"_s.arg(rc)));
            if(rc == 0) { ++accepted; QVERIFY(QFileInfo::exists(portalPath)); QFile::remove(portalPath); }
            else QVERIFY2(!QFileInfo::exists(portalPath), qPrintable(prefix.left(40)));
        }
        QVERIFY(accepted >= 9);
    }

    // REMOVE as root: for EACH of the two fixed paths root itself checks (not a link, a regular file, our marker, not a file of the package) and only then
    // removes; one that fails the check keeps BOTH files (exit 3, nothing deleted)
    void theRemoveScriptChecksEveryPathAsRootBeforeDeletingAnything() {
        const QString serviceName = u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s, portalName = u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s;
        struct Case { QString name; std::function<void(const QString&, const QString&, const QString&, const QString&)> make; int rc; bool removed; };
        const QByteArray ours = "# Installed by ExplorerQt\n[x]\n";
        const QList<Case> cases = {
            {u"both ours"_s, [&](const QString& p, const QString& s, const QString&, const QString&) { writeFile(p, ours); writeFile(s, ours); }, 0, true},
            {u"only the service, ours"_s, [&](const QString&, const QString& s, const QString&, const QString&) { writeFile(s, ours); }, 0, true},
            {u"none"_s, [](const QString&, const QString&, const QString&, const QString&) {}, 0, true},
            {u"portal ours, service without the marker"_s, [&](const QString& p, const QString& s, const QString&, const QString&) { writeFile(p, ours); writeFile(s, "[D-BUS Service]\nName=other\n"); }, 3, false},
            {u"portal without the marker, service ours"_s, [&](const QString& p, const QString& s, const QString&, const QString&) { writeFile(p, "[portal]\n"); writeFile(s, ours); }, 3, false},
            {u"portal is a link"_s, [&](const QString& p, const QString& s, const QString&, const QString& canary) { QFile::link(canary, p); writeFile(s, ours); }, 3, false},
            {u"service is a dangling link"_s, [&](const QString& p, const QString& s, const QString&, const QString&) { writeFile(p, ours); QFile::link(u"/nonexistent/x"_s, s); }, 3, false},
            {u"service is a directory"_s, [&](const QString& p, const QString& s, const QString&, const QString&) { writeFile(p, ours); QDir().mkpath(s); }, 3, false},
            {u"portal listed by the package"_s, [&](const QString& p, const QString& s, const QString& dpkg, const QString&) { writeFile(p, ours); writeFile(s, ours); writeFile(dpkg + u"/explorerqt.list"_s, (p + u"\n"_s).toUtf8()); }, 3, false},
            {u"service listed by a multiarch list"_s, [&](const QString& p, const QString& s, const QString& dpkg, const QString&) { writeFile(p, ours); writeFile(s, ours); writeFile(dpkg + u"/explorerqt:amd64.list"_s, (u"/opt\n"_s + s + u"\n"_s).toUtf8()); }, 3, false},
        };
        for(const Case& c : cases) {
            QTemporaryDir t{sandboxBase() + u"/pp-XXXXXX"_s};
            QVERIFY(t.isValid());
            const QString sys = t.path() + u"/sys"_s, tmp = t.path() + u"/tmp"_s, dpkg = t.path() + u"/dpkg"_s, canary = t.path() + u"/canary"_s;
            QDir().mkpath(tmp); QDir().mkpath(dpkg);
            QVERIFY(writeFile(canary, "canary\n"));
            const QString portal = sys + portalName, service = sys + serviceName;
            QDir().mkpath(QFileInfo(portal).absolutePath()); QDir().mkpath(QFileInfo(service).absolutePath());
            c.make(portal, service, dpkg, canary);
            const auto lexists = [](const QString& p) { return QFileInfo(p).isSymLink() || QFileInfo::exists(p); };
            const auto before = snapshot(t.path());
            QCOMPARE(runSh(sandboxedScript(Elev::kRemoveScript, sys, dpkg), {}, tmp), c.rc);
            QVERIFY2(c.removed == (!lexists(portal) && !lexists(service)), qPrintable(c.name));
            if(!c.removed) QVERIFY2(difference(before, snapshot(t.path())).isEmpty(), qPrintable(c.name + u": "_s + difference(before, snapshot(t.path())).join(u' ')));
            QCOMPARE(readFile(canary), QByteArray("canary\n"));
        }
    }

    // ---- remove: only our files, the .deb's are left alone, and the option ON is a warning first
    void removeAsksOnceRunsRmOnTheTwoFixedPathsAndRefreshes() {
        Rig rig(/*filesOurs=*/true);
        const auto rootBefore = snapshot(rig.sb.root);
        auto* d = open(rig.env());
        QVERIFY(d);
        QCOMPARE(labelText(u"portalStatusFiles"_s), u"instalados"_s);
        QVERIFY(buttonShown("portalRemoveSystem") && !buttonShown("portalInstallSystem"));
        QVERIFY(find<QWidget>(u"portalFilesBox"_s)->isVisibleTo(d));
        const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalRemoveSystem"), Qt::LeftButton); }, u"Remover"_s);
        QVERIFY(seen.seen);
        QCOMPARE(seen.defaultButton, u"Cancelar"_s);
        QCOMPARE(seen.info.count(u"/usr/share/"_s), 2);
        QCOMPARE(seen.formats.at(0), int(Qt::PlainText));
        const QString result = waitForResult();
        QVERIFY2(result.startsWith(u"Concluído: os arquivos do sistema foram removidos."_s), qPrintable(result));
        QCOMPARE(rig.stub.calls(), 1);
        QCOMPARE(rig.stub.argv(), (QStringList{u"--disable-internal-agent"_s, u"/usr/bin/sh"_s, u"-c"_s, QString::fromLatin1(Elev::kRemoveScript), u"explorerqt-system-files"_s}));
        QVERIFY(Elev::kRemoveScript[0] == '#' && QString::fromLatin1(Elev::kRemoveScript).startsWith(u"# ExplorerQt: remove the portal files\n"_s));
        QVERIFY(QString(u"/usr/bin/sh -c "_s + QString::fromLatin1(Elev::kRemoveScript)).left(38).contains(u"# ExplorerQt: remove"_s));
        QVERIFY(!QFileInfo::exists(rig.portalDest()) && !QFileInfo::exists(rig.serviceDest()));
        QCOMPARE(labelText(u"portalStatusFiles"_s), u"não instalados"_s);   // by itself
        QVERIFY(!buttonShown("portalRemoveSystem") && buttonShown("portalInstallSystem"));
        // nothing but those two files left the sandbox
        QCOMPARE(fileDifference(rootBefore, snapshot(rig.sb.root)), (QStringList{u"usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s, u"usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s}));
    }
    void removeNeverTouchesAFileThatIsNotOursOrBelongsToThePackage() {
        {   // somebody else's file in the place of one of ours, a link
            Rig rig(true);
            writeFile(rig.serviceDest(), "[D-BUS Service]\nName=something.else\nExec=/bin/true\n");   // no marker
            auto* d = open(rig.env());
            QVERIFY(d);
            QVERIFY(!buttonShown("portalRemoveSystem"));
            button("portalRemoveSystem")->click();
            QCOMPARE(rig.stub.calls(), 0);
            QVERIFY(QFileInfo::exists(rig.portalDest()) && QFileInfo::exists(rig.serviceDest()));
        }
        {
            Rig rig(true);
            QFile::remove(rig.portalDest());
            QVERIFY(QFile::link(u"/etc/hostname"_s, rig.portalDest()));
            auto* d = open(rig.env());
            QVERIFY(d);
            QVERIFY(!buttonShown("portalRemoveSystem"));
            button("portalRemoveSystem")->click();
            QCOMPARE(rig.stub.calls(), 0);
            QVERIFY(QFileInfo(rig.portalDest()).isSymLink());
        }
        {   // listed by the explorerqt package: the package manager removes it
            Rig rig(true);
            writeFile(rig.sb.tmp.path() + u"/dpkg/explorerqt.list"_s, (u"/opt\n"_s + u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal\n"_s).toUtf8());
            // the sandbox files are not at /usr/share: list the real sandbox paths as well
            writeFile(rig.sb.tmp.path() + u"/dpkg/explorerqt.list"_s, (rig.portalDest() + u"\n"_s + rig.serviceDest() + u"\n"_s).toUtf8());
            auto* d = open(rig.env());
            QVERIFY(d);
            QVERIFY(!buttonShown("portalRemoveSystem"));
            button("portalRemoveSystem")->click();
            QCOMPARE(rig.stub.calls(), 0);
            QVERIFY(QFileInfo::exists(rig.portalDest()));
        }
    }
    void removingWithTheOptionOnWarnsAndOffersToDisableFirst() {
        for(const QString& answer : {u"Cancelar"_s, u"Desativar primeiro"_s}) {
            Rig rig(true);
            QVERIFY(Opt::enable(rig.sb.dirs).outcome == Opt::Outcome::Done);
            auto* d = open(rig.env());
            QVERIFY(d);
            QCOMPARE(labelText(u"portalStatusState"_s), u"ativado"_s);
            QVERIFY(buttonShown("portalRemoveSystem"));
            const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalRemoveSystem"), Qt::LeftButton); }, answer);
            QVERIFY(seen.seen);
            QVERIFY2(seen.text.contains(u"A opção está ativada"_s) && seen.text.contains(u"ficam sem diálogo de abrir e salvar"_s), qPrintable(seen.text));
            QCOMPARE(seen.defaultButton, u"Cancelar"_s);
            QVERIFY2(seen.buttons.contains(u"Desativar primeiro"_s) && seen.buttons.contains(u"Cancelar"_s), qPrintable(seen.buttons));
            QCOMPARE(rig.stub.calls(), 0);   // never elevated with the option on
            QVERIFY(QFileInfo::exists(rig.portalDest()) && QFileInfo::exists(rig.serviceDest()));
            if(answer == u"Cancelar"_s) {
                QCOMPARE(Opt::status(rig.sb.dirs).mode, Opt::Mode::Enabled);
            } else {
                QCOMPARE(Opt::status(rig.sb.dirs).mode, Opt::Mode::Disabled);   // the user's file only: no root
                QCOMPARE(labelText(u"portalStatusState"_s), u"desativado"_s);
                QVERIFY(find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));   // and the restart advice, as for any disable
            }
            closeDialog();
        }
    }
    void installIsNotOfferedOverSomebodyElsesFile() {
        Rig rig;
        writeFile(rig.serviceDest(), "[D-BUS Service]\nName=other\nExec=/bin/true\n");
        auto* d = open(rig.env());
        QVERIFY(d);
        QVERIFY(!buttonShown("portalInstallSystem"));
        QVERIFY2(labelText(u"portalFilesText"_s).contains(u"não é do ExplorerQt"_s), qPrintable(labelText(u"portalFilesText"_s)));
        button("portalInstallSystem")->click();
        QCOMPARE(rig.stub.calls(), 0);
        QCOMPARE(readFile(rig.serviceDest()), QByteArray("[D-BUS Service]\nName=other\nExec=/bin/true\n"));
    }
    void aFailedStartOfThePkexecProgramIsReported() {
        Rig rig;
        const QString broken = rig.sb.tmp.path() + u"/broken"_s;
        writeFile(broken, "not a program\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);   // executable bit, no interpreter line: exec fails
        auto env = rig.env();
        env.elevator = broken;
        auto* d = open(env);
        QVERIFY(d);
        withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        const QString result = waitForResult();
        QVERIFY2(result.startsWith(u"Falhou"_s), qPrintable(result));
        QVERIFY(button("portalInstallSystem")->isEnabled());
        QCOMPARE(workDirs(), QStringList());
    }
    void theKeyboardReachesTheNewButtonsInOrder() {
        Rig rig(true);
        auto* d = open(rig.env());
        QVERIFY(d);
        d->activateWindow();
        QTRY_VERIFY(d->isActiveWindow());
        auto* toggle = button("portalToggle");
        toggle->setFocus(Qt::TabFocusReason);
        QTRY_VERIFY(toggle->hasFocus());
        QTest::keyClick(d, Qt::Key_Tab);
        QCOMPARE(d->focusWidget(), static_cast<QWidget*>(button("portalRemoveSystem")));
        // Space on it opens the confirmation (Cancel by default): from the keyboard, still nothing happens without a second decision
        const BoxSeen seen = withButton([&] { QTest::keyClick(button("portalRemoveSystem"), Qt::Key_Space); }, u"Cancelar"_s);
        QVERIFY(seen.seen);
        QCOMPARE(rig.stub.calls(), 0);
    }

    // ---- theme / DPR / font: every state is legible and every text fits (the CTest entries run this at DPR 1/1.5/2 x font 1/1.2/1.5)
    // ---- w31 FD-6b: with the REAL English catalogues (en, en_GB) the page, its confirmation boxes and the result of every action show no Portuguese ----
    void theEnglishCataloguesLeaveNoPortugueseOnThePageOrInItsBoxes_data() {
        QTest::addColumn<QString>("lang");
        QTest::newRow("en") << u"en"_s;
        QTest::newRow("en_GB") << u"en_GB"_s;
    }
    void theEnglishCataloguesLeaveNoPortugueseOnThePageOrInItsBoxes() {
        QFETCH(QString, lang);
        QTranslator translator;
        QVERIFY(translator.load(QString::fromUtf8(APP_QM_DIR) + u"/pcmanfm-qt_"_s + lang + u".qm"_s));
        QVERIFY(QCoreApplication::installTranslator(&translator));
        struct Uninstall { QTranslator* t; ~Uninstall() { QCoreApplication::removeTranslator(t); } } uninstall{&translator};
        const QString canceled = lang == u"en_GB"_s ? u"Cancelled"_s : u"Canceled"_s;
        QStringList problems;
        const auto check = [&](const QString& where, const QString& text) {
            const QString bad = portugueseIn(text);
            if(!bad.isEmpty()) problems << where + u": \""_s + bad + u"\" in \""_s + text.left(110) + u"\""_s;
        };
        const auto sweep = [&](const QString& where) {   // every text of the page (visible or not): labels, buttons, group titles, tool tips, accessible texts
            auto* page = dialog_ ? dialog_->findChild<ExplorerPortalPage*>() : nullptr;
            if(!page) { problems << where + u": no page"_s; return; }
            for(QWidget* w : page->findChildren<QWidget*>()) {
                if(auto* l = qobject_cast<QLabel*>(w)) check(where + u" label "_s + w->objectName(), l->text());
                if(auto* b = qobject_cast<QAbstractButton*>(w)) check(where + u" button "_s + w->objectName(), b->text());
                if(auto* g = qobject_cast<QGroupBox*>(w)) check(where + u" group"_s, g->title());
                check(where + u" tooltip "_s + w->objectName(), w->toolTip());
                check(where + u" accessible name "_s + w->objectName(), w->accessibleName());
                check(where + u" accessible description "_s + w->objectName(), w->accessibleDescription());
            }
            for(const QListWidget* list : dialog_->findChildren<QListWidget*>())
                for(int i = 0; i < list->count(); ++i) check(where + u" page list"_s, list->item(i)->text());
        };
        const auto checkBox = [&](const QString& where, const BoxSeen& s) {
            QVERIFY2(s.seen, qPrintable(where + u": no box"_s));
            check(where + u" title"_s, s.title);
            check(where + u" text"_s, s.text);
            check(where + u" info"_s, s.info);
            check(where + u" buttons"_s, s.buttons);
        };
        const auto install = [&](Rig&, const QString& answer, const QString& where) {
            const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, answer);
            checkBox(where, seen);
            return seen;
        };

        {   // nothing installed: the page, the install box, a successful install
            Rig rig;
            QVERIFY(open(rig.env()));
            sweep(u"initial"_s);
            QCOMPARE(labelText(u"portalStatusFiles"_s), u"not installed"_s);
            QCOMPARE(button("portalInstallSystem")->text(), u"Install system files"_s);
            const BoxSeen seen = install(rig, u"Install"_s, u"install box"_s);
            QVERIFY2(seen.buttons.contains(u"Install|"_s) && seen.buttons.contains(u"Cancel|"_s), qPrintable(seen.buttons));
            QCOMPARE(seen.defaultButton, u"Cancel"_s);
            QVERIFY2(seen.text.contains(u"plain text files"_s) && seen.text.contains(u"click Turn on"_s) && seen.text.contains(u"/usr/bin/sh"_s) && seen.text.contains(u"doesn't prove who asked for it"_s) && seen.text.contains(u"only after you have clicked Install here"_s), qPrintable(seen.text));
            QVERIFY2(seen.info.startsWith(u"Files that will be written:\n"_s) && seen.info.contains(u"every user of this computer"_s) && seen.info.contains(u"point to this installation, in "_s), qPrintable(seen.info));
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"Done: the system files were installed. Nothing was turned on"_s), qPrintable(result));
            check(u"install result"_s, result);
            sweep(u"after install"_s);
            QCOMPARE(labelText(u"portalStatusFiles"_s), u"installed"_s);
            closeDialog();
        }
        {   // the confirmation answered Cancel, and the exit codes of pkexec
            Rig rig;
            QVERIFY(open(rig.env()));
            install(rig, u"Cancel"_s, u"install box (cancel)"_s);
            QCOMPARE(rig.stub.calls(), 0);
            QCOMPARE(labelText(u"portalElevateState"_s), canceled + u": nothing was changed."_s);
            check(u"cancel result"_s, labelText(u"portalElevateState"_s));
            sweep(u"after cancel"_s);
            closeDialog();
        }
        struct Mode { QString mode, starts; };
        const QList<Mode> modes = {{u"rc126"_s, canceled + u": the password wasn't entered, or the system didn't authorize it. Nothing was changed."_s},
                                   {u"rc127"_s, u"Failed: the system didn't open the password window"_s}, {u"rc5"_s, u"Failed (code 5). The status above shows what exists now."_s},
                                   {u"rc3"_s, u"Failed: for safety the administrator did not write anything: one of the two destination files already exists and doesn't belong to ExplorerQt"_s},
                                   {u"rc0"_s, u"Failed: the command finished without an error, but the files don't appear as expected. Check the status above."_s}};
        for(const Mode& m : modes) {
            Rig rig(false, m.mode);
            QVERIFY(open(rig.env()));
            install(rig, u"Install"_s, m.mode + u" box"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(m.starts), qPrintable(m.mode + u": "_s + result));
            check(m.mode + u" result"_s, result);
            sweep(m.mode + u" page"_s);
            closeDialog();
        }
        {   // the request is running, then cancelled by the user
            Rig rig(false, u"sleep"_s);
            QVERIFY(open(rig.env()));
            install(rig, u"Install"_s, u"sleep box"_s);
            QTRY_COMPARE(rig.stub.calls(), 1);
            QVERIFY2(labelText(u"portalElevateState"_s).startsWith(u"Installing the system files... enter the password in the system window."_s), qPrintable(labelText(u"portalElevateState"_s)));
            check(u"running"_s, labelText(u"portalElevateState"_s));
            sweep(u"running page"_s);
            QCOMPARE(button("portalElevateCancel")->text(), u"Cancel the request"_s);
            QTest::mouseClick(button("portalElevateCancel"), Qt::LeftButton);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(canceled + u": the request was stopped. The status above shows what exists now."_s), qPrintable(result));
            check(u"interrupted"_s, result);
            closeDialog();
        }
        {   // the request cannot be stopped (the password was already given): the page says so and is free again
            Rig rig(false, u"stubborn2"_s);
            Elev::setSignalFunctionForTesting([](long, int) { errno = EPERM; return -1; });
            QVERIFY(open(rig.env()));
            install(rig, u"Install"_s, u"stubborn box"_s);
            QTRY_COMPARE(rig.stub.calls(), 1);
            QTest::mouseClick(button("portalElevateCancel"), Qt::LeftButton);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"The request may still be running: it is already past the password window"_s) && result.contains(u"reopen the page"_s), qPrintable(result));
            check(u"still running"_s, result);
            sweep(u"still running page"_s);
            QTRY_COMPARE_WITH_TIMEOUT(Elev::releasedJobsPending(), 0, 8000);
            Elev::setSignalFunctionForTesting(nullptr);
            closeDialog();
        }
        {   // the removal that root refuses
            Rig rig(true, u"rc3"_s);
            QVERIFY(open(rig.env()));
            withButton([&] { QTest::mouseClick(button("portalRemoveSystem"), Qt::LeftButton); }, u"Remove"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"Failed: for safety the administrator did not delete anything"_s), qPrintable(result));
            check(u"remove refused"_s, result);
            closeDialog();
        }
        {   // pkexec cannot start
            Rig rig;
            const QString broken = rig.sb.tmp.path() + u"/broken"_s;
            writeFile(broken, "not a program\n", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            auto env = rig.env();
            env.elevator = broken;
            QVERIFY(open(env));
            install(rig, u"Install"_s, u"broken box"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"Failed: "_s), qPrintable(result));
            check(u"broken result"_s, result);
            closeDialog();
        }
        {   // files ours: the remove box, the successful removal, the removal that leaves the files
            Rig rig(true);
            QVERIFY(open(rig.env()));
            sweep(u"installed page"_s);
            QCOMPARE(button("portalRemoveSystem")->text(), u"Remove system files"_s);
            const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalRemoveSystem"), Qt::LeftButton); }, u"Remove"_s);
            checkBox(u"remove box"_s, seen);
            QVERIFY2(seen.info.startsWith(u"Files that will be removed:\n"_s) && seen.text.contains(u"/usr/bin/sh"_s) && seen.text.contains(u"only after you have clicked Remove here"_s) && seen.text.contains(u"portals.conf"_s), qPrintable(seen.text + seen.info));
            QCOMPARE(seen.defaultButton, u"Cancel"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"Done: the system files were removed."_s), qPrintable(result));
            check(u"remove result"_s, result);
            sweep(u"after remove"_s);
            closeDialog();
        }
        {
            Rig rig(true, u"rc0"_s);
            QVERIFY(open(rig.env()));
            withButton([&] { QTest::mouseClick(button("portalRemoveSystem"), Qt::LeftButton); }, u"Remove"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"Failed: the command finished without an error, but the files still appear."_s), qPrintable(result));
            check(u"remove (files remain) result"_s, result);
            closeDialog();
        }
        for(const QString& answer : {u"Cancel"_s, u"Turn off first"_s}) {   // removing with the option turned on
            Rig rig(true);
            QVERIFY(Opt::enable(rig.sb.dirs).outcome == Opt::Outcome::Done);
            QVERIFY(open(rig.env()));
            sweep(u"enabled page"_s);
            const BoxSeen seen = withButton([&] { QTest::mouseClick(button("portalRemoveSystem"), Qt::LeftButton); }, answer);
            checkBox(u"disable first box ("_s + answer + u")"_s, seen);
            QVERIFY2(seen.text.startsWith(u"The option is turned on."_s) && seen.buttons.contains(u"Turn off first|"_s) && seen.buttons.contains(u"Cancel|"_s), qPrintable(seen.text + seen.buttons));
            QCOMPARE(seen.defaultButton, u"Cancel"_s);
            sweep(u"after disable-first box"_s);
            closeDialog();
        }
        {   // the explanations of the files box, one per situation
            {   Sandbox sb({}, false, /*script=*/false);   // a development build: no script, no installed copy
                QVERIFY(open(sb.environment()));
                sweep(u"no script"_s);
                QVERIFY2(labelText(u"portalFilesText"_s).contains(u"scripts/portal-system-files.sh"_s) && labelText(u"portalFilesText"_s).contains(u"installation files weren't found"_s), qPrintable(labelText(u"portalFilesText"_s)));
                closeDialog(); }
            {   Sandbox sb;   // the .service names a program that is gone
                QFile::remove(sb.appDir + u"/explorerqt-portal"_s);
                QVERIFY(open(sb.environment()));
                sweep(u"backend gone"_s);
                QVERIFY2(labelText(u"portalFilesText"_s).contains(u"wasn't found"_s), qPrintable(labelText(u"portalFilesText"_s)));
                closeDialog(); }
            {   Rig rig;   // a folder name the root script refuses
                const QString prefix = rig.sb.tmp.path() + u"/with space"_s;
                addInstalledCopy(prefix);
                auto env = rig.env();
                env.appDir = prefix + u"/libexec"_s;
                QVERIFY(open(env));
                sweep(u"hostile prefix"_s);
                QVERIFY2(labelText(u"portalFilesText"_s).contains(u"characters that aren't accepted"_s), qPrintable(labelText(u"portalFilesText"_s)));
                closeDialog(); }
            {   Rig rig;   // somebody else's file in place of ours
                writeFile(rig.serviceDest(), "[D-BUS Service]\nName=other\nExec=/bin/true\n");
                QVERIFY(open(rig.env()));
                sweep(u"not ours"_s);
                QVERIFY2(labelText(u"portalFilesText"_s).contains(u"doesn't belong to ExplorerQt"_s), qPrintable(labelText(u"portalFilesText"_s)));
                closeDialog(); }
            {   Rig rig;   // an installation below /tmp: the administrator step does not accept it
                QTemporaryDir tmpCopy{u"/tmp/pp-XXXXXX"_s};
                QVERIFY(tmpCopy.isValid());
                addInstalledCopy(tmpCopy.path() + u"/app"_s);
                auto env = rig.env();
                env.appDir = tmpCopy.path() + u"/app/libexec"_s;
                QVERIFY(open(env));
                sweep(u"prefix below /tmp"_s);
                QVERIFY2(labelText(u"portalFilesText"_s).contains(u"outside temporary folders"_s), qPrintable(labelText(u"portalFilesText"_s)));
                closeDialog(); }
            {   Rig rig;   // no pkexec on the computer
                auto env = rig.env();
                env.elevator = rig.sb.tmp.path() + u"/does-not-exist/pkexec"_s;
                QVERIFY(open(env));
                sweep(u"no pkexec"_s);
                QVERIFY2(labelText(u"portalFilesText"_s).contains(u"doesn't have pkexec"_s), qPrintable(labelText(u"portalFilesText"_s)));
                closeDialog(); }
        }
        // the two messages with a %1 the sandbox cannot provoke (a failed mkdtemp / a program that cannot start): the catalogue must still answer in English
        for(const char* source : {"Falhou: não foi possível preparar a instalação (%1). Nada foi alterado.", "Falhou: não foi possível iniciar a remoção (%1). Nada foi alterado.",
                                  "Cancelado: ninguém respondeu à janela de senha a tempo. O estado acima mostra o que existe agora.",
                                  "Falhou: por segurança o administrador não apagou nada: um dos dois arquivos não é do ExplorerQt, é um link ou pertence ao pacote .deb."}) {
            const QString text = QCoreApplication::translate("PCManFM::ExplorerPortalPage", source);
            check(u"catalogue"_s, text);
            QVERIFY2(text.startsWith(u"Failed: "_s) || text.startsWith(canceled + u": "_s), qPrintable(text));
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
    }

    void textFitMatrix() {
        QStringList problems;
        for(bool dark : {true, false}) {
            setScheme(dark);
            for(State s : {State::MissingFiles, State::MissingScript, State::Ready, State::JustEnabled, State::EnabledOpened, State::ModifiedByOthers,
                           State::Installable, State::Installing, State::InstallFailed, State::InstallDone, State::Removable}) {
                const bool elevated = s >= State::Installable;
                std::unique_ptr<Sandbox> plain;
                std::unique_ptr<Rig> rig;
                if(elevated) rig = std::make_unique<Rig>(s == State::Removable, s == State::Installing ? u"sleep"_s : s == State::InstallFailed ? u"rc127"_s : u"run"_s);
                else plain = std::make_unique<Sandbox>(QString(), s != State::MissingFiles && s != State::MissingScript, s != State::MissingScript);
                Sandbox& sb = elevated ? rig->sb : *plain;
                prepare(sb, s);
                auto* d = open(elevated ? rig->env() : sb.environment());
                const QString tag = QStringLiteral("page %1 %2").arg(int(s)).arg(dark ? u"dark"_s : u"light"_s);
                if(!d) { problems << tag + u" not exposed"_s; continue; }
                if(elevated) {   // the confirmation boxes are audited too (and answered)
                    const auto audit = [&](ExplorerMessageBox* box) {
                        TextFit::Audit a(tag + u" box"_s);
                        a.run(box);
                        for(const auto& issue : a.issues()) problems << issue.str();
                        problems += TextFit::screenLimitProblems(a.limited(), {}, 0);
                    };
                    const char* name = s == State::Removable ? "portalRemoveSystem" : "portalInstallSystem";
                    if(s == State::Installable || s == State::Removable) withButton([&] { QTest::mouseClick(button(name), Qt::LeftButton); }, u"Cancelar"_s, audit);
                    else if(s == State::InstallDone) { withButton([&] { QTest::mouseClick(button(name), Qt::LeftButton); }, u"Instalar"_s); waitForResult(); }
                    else { withButton([&] { QTest::mouseClick(button(name), Qt::LeftButton); }, u"Instalar"_s, audit); if(s == State::InstallFailed) waitForResult(); }
                    QTest::qWait(60);
                }
                if(s == State::JustEnabled) QVERIFY(!clickToggle().seen);   // enabled in this window: the restart notice is on screen
                QTest::qWait(60);
                TextFit::Audit a(tag);
                a.run(d);
                for(const auto& issue : a.issues()) problems << issue.str();
                const auto limited = TextFit::screenLimitProblems(a.limited(), {}, 0);
                problems += limited;
                problems += legibility(d, tag);
                // the area never scrolls sideways (its bar is off): a text wider than the window would be hidden, and the audit trusts a scroll area's content
                if(auto* page = find<QScrollArea>(u"portalPage"_s)) {
                    if(page->widget()->width() > page->viewport()->width()) problems << tag + QStringLiteral(": a página é mais larga (%1) que a área visível (%2): texto fora da janela").arg(page->widget()->width()).arg(page->viewport()->width());
                    for(QLabel* l : page->widget()->findChildren<QLabel*>()) {
                        if(!l->isVisibleTo(page->widget()) || l->text().isEmpty()) continue;
                        const QRect r(l->mapTo(page->widget(), QPoint(0, 0)), l->size());
                        if(r.right() >= page->viewport()->width() || r.left() < 0) problems << tag + QStringLiteral(": %1 sai da área visível").arg(l->objectName());
                    }
                }
                shot(QStringLiteral("state%1").arg(int(s)), dark);
                closeDialog();
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }
    void aMirroredLayoutKeepsPathsAndCommandsLeftToRightAndFits() {
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        Rig rig(false, u"rc126"_s);   // the install button is on the page: the mirrored layout shows it too
        auto* d = open(rig.env());
        QVERIFY(d);
        QVERIFY(buttonShown("portalInstallSystem") && find<QLabel>(u"portalFilesCommand"_s)->isVisibleTo(d));
        for(const char* name : {"portalFilesCommand", "portalStatusConf", "portalRestartCommand"}) {
            auto* l = find<QLabel>(QString::fromLatin1(name));
            QVERIFY2(l, name);
            QCOMPARE(l->layoutDirection(), Qt::LeftToRight);   // a path / command is Latin text: it must not be reordered by the mirrored paragraph
        }
        TextFit::Audit a(u"rtl"_s);
        a.run(d);
        QStringList problems;
        for(const auto& issue : a.issues()) problems << issue.str();
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        shot(u"rtl"_s, false);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + QStringLiteral("/.local/state")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "system");   // with LC_ALL=C: the source language of the page (Portuguese)
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("portalprefs-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    PortalPrefsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_portalprefs.moc"
