// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Lote FD-9: a página «Usar este diálogo em outros aplicativos» das Preferências (opt-in do portal de arquivos). Tudo roda com HOME/XDG privados e com os
// diretórios do módulo ExplorerPortalOptIn apontados para um sandbox; o teste compara a árvore inteira antes/depois de cada ação para provar que nada é
// gravado fora do que o módulo grava (o portals.conf privado e o registro), que nada é gravado antes de «Ativar» e que o programa nunca toca nos
// «arquivos do sistema» (que ele só mostra como comando).
//   PORTALPREFS_SHOTS=<dir>  grava uma captura de cada estado (claro/escuro) para olhar com os próprios olhos.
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

// A sandbox for the module: every directory it reads or writes lives below `root`. `systemFiles` = the two inert files + the program they name.
struct Sandbox {
    QTemporaryDir tmp{QDir::tempPath() + u"/pp-XXXXXX"_s};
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

QString allowedPrograms() { return u"/usr/bin/sh /usr/bin/mktemp /usr/bin/rm /usr/bin/install /usr/bin/grep"_s; }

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
        writeFile(dir + u"/pkexec"_s, R"SH(#!/bin/sh
d=$(dirname "$0")
n=$(cat "$d/count" 2>/dev/null || echo 0); n=$((n+1)); echo $n > "$d/count"
: > "$d/argv.$n"; for a in "$@"; do printf '%s\0' "$a" >> "$d/argv.$n"; done
echo $$ > "$d/pid.$n"
[ "$1" = --disable-internal-agent ] && shift
prog=$1; shift
if [ "$prog" = /usr/bin/sh ]; then
  # facts at the instant of the call: the private directory of the two files and their content
  stat -c %a "$(dirname "$4")" > "$d/dirmode.$n"; dirname "$4" > "$d/dirname.$n"
  cp -- "$4" "$d/p.$n"; cp -- "$5" "$d/s.$n"
fi
mode=$(cat "$d/mode")
sysroot=$(cat "$d/sysroot")
case "$mode" in
  rc*) code=${mode#rc}; [ "$code" = 127 ] && echo "No authentication agent found." >&2; exit "$code" ;;
  sleep) exec sleep 30 ;;
  run)
    if [ -f "$d/swap" ]; then sh "$d/swap" "$4" "$5"; fi
    if [ "$prog" = /usr/bin/sh ]; then
      script=$(printf '%s' "$2" | sed -e "s#/usr/share#$sysroot/usr/share#g" -e 's# -o root -g root##g')
      exec /usr/bin/sh -c "$script" "$3" "$4" "$5" "$6"
    fi
    args=""; for a in "$@"; do case "$a" in /usr/share/*) a="$sysroot$a";; esac; set -- "$@" "$a"; shift; done
    exec "$prog" "$@" ;;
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
            const Elev::Rendered r = Elev::render(sb.prefix + u"/share/explorerqt/portal"_s, sb.prefix);
            writeFile(sb.dirs.portalDir + u"/explorerqt.portal"_s, r.portal);
            writeFile(sb.dirs.dataDir + u"/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s, r.service);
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
    const QString plain = Qt::mightBeRichText(text) ? QTextDocumentFragment::fromHtml(text).toPlainText() : text;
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
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
        QApplication::setPalette(oldPalette_);
        QGuiApplication::clipboard()->clear();
    }

    // ---- the page exists, after Idioma, and selectPage("portal") finds it
    void thePageIsListedAfterLanguageAndSelectable() {
        Sandbox sb;
        auto* d = open(sb.environment(), false);
        QVERIFY(d);
        auto* list = d->findChild<QListWidget*>();
        QVERIFY(list);
        QStringList items;
        for(int i = 0; i < list->count(); ++i) items << list->item(i)->text();
        const int lang = items.indexOf(u"Idioma / Language"_s);
        QVERIFY2(lang >= 0 && lang + 1 < items.size(), qPrintable(items.join(u'|')));
        QCOMPARE(items.at(lang + 1), u"Outros aplicativos"_s);
        d->selectPage(u"portal"_s);
        QCOMPARE(list->currentRow(), lang + 1);
        auto* stack = d->findChild<QStackedWidget*>();
        QVERIFY(stack && stack->currentWidget() == d->findChild<QWidget*>(u"portalPage"_s));
        QVERIFY(find<QGroupBox>(u"portalGroup"_s) && find<QGroupBox>(u"portalGroup"_s)->title() == u"Usar este diálogo em outros aplicativos"_s);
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
        QTemporaryDir t{QDir::tempPath() + u"/pp-XXXXXX"_s};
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
        QTemporaryDir t{QDir::tempPath() + u"/pp-XXXXXX"_s};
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
            QTemporaryDir t{QDir::tempPath() + u"/pp-XXXXXX"_s};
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

    // (a)+(b) the exact elevated argv, the private directory, the content, the automatic refresh, nothing touched outside the sandbox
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
        // the confirmation: plain text, lists exactly the two files, says they are inert, Cancelar is the default
        QVERIFY2(seen.formats.size() == 2 && seen.formats.at(0) == int(Qt::PlainText) && seen.formats.at(1) == int(Qt::PlainText), "plain text");
        QVERIFY2(seen.info.contains(u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s) && seen.info.contains(u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s), qPrintable(seen.info));
        QCOMPARE(seen.info.count(u"/usr/share/"_s), 2);
        QVERIFY2(seen.text.contains(u"inertes"_s) && seen.text.contains(u"não ligam nada sozinhos"_s) && seen.text.contains(u"clicar em Ativar"_s), qPrintable(seen.text));
        QCOMPARE(seen.defaultButton, u"Cancelar"_s);
        QVERIFY2(seen.info.contains(rig.sb.prefix + u"/libexec/explorerqt-portal"_s), qPrintable(seen.info));
        const QString result = waitForResult();
        QVERIFY2(result.startsWith(u"Concluído: os arquivos do sistema foram instalados"_s), qPrintable(result));
        QVERIFY(result.contains(u"Nada foi ligado"_s));
        // ONE pkexec, ONE password
        QCOMPARE(rig.stub.calls(), 1);
        const QStringList argv = rig.stub.argv();
        QCOMPARE(argv.size(), 8);
        QCOMPARE(argv.at(0), u"--disable-internal-agent"_s);
        QCOMPARE(argv.at(1), u"/usr/bin/sh"_s);
        QCOMPARE(argv.at(2), u"-c"_s);
        QCOMPARE(argv.at(3), QString::fromLatin1(Elev::kInstallScript));   // the constant script, nothing interpolated
        QCOMPARE(argv.at(4), u"explorerqt-system-files"_s);
        QCOMPARE(argv.at(7), rig.sb.prefix);
        // nothing of the user's copy is executed or even named as a program; no path of a user-writable install in the command
        QVERIFY(!argv.at(3).contains(rig.sb.prefix) && !argv.at(3).contains(QDir::homePath()));
        for(const QString& a : argv) {
            QVERIFY2(!a.contains(u".local/opt"_s) && !a.contains(u"portal-system-files.sh"_s), qPrintable(a));
        }
        const QRegularExpression programs(u"/usr/bin/[a-z]+"_s);
        QStringList seenPrograms;
        for(auto it = programs.globalMatch(argv.at(3)); it.hasNext();) seenPrograms << it.next().captured();
        seenPrograms.removeDuplicates();
        for(const QString& p : std::as_const(seenPrograms)) QVERIFY2(allowedPrograms().split(u' ').contains(p), qPrintable(p));
        QVERIFY(seenPrograms.contains(u"/usr/bin/install"_s));
        QStringList dests;
        for(auto it = QRegularExpression(u"/usr/share/[A-Za-z0-9_./-]+"_s).globalMatch(argv.at(3)); it.hasNext();) dests << it.next().captured();
        QCOMPARE(dests, (QStringList{u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s, u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s}));
        // the two sources are in a private 0700 directory the app made, below the temporary directory, named like no user install
        QCOMPARE(QFileInfo(argv.at(5)).absolutePath(), QFileInfo(argv.at(6)).absolutePath());
        QVERIFY2(argv.at(5).startsWith(QDir::tempPath() + u"/explorerqt-portal-"_s), qPrintable(argv.at(5)));
        QCOMPARE(rig.stub.recorded(u"dirmode"_s).trimmed(), u"700"_s);
        // the content the app rendered (before root checks it again)
        QCOMPARE(rig.stub.recorded(u"p"_s).toUtf8(), readFile(rig.sb.prefix + u"/share/explorerqt/portal/explorerqt.portal"_s));
        const QString service = rig.stub.recorded(u"s"_s);
        QVERIFY2(service.contains(u"\nExec="_s + rig.sb.prefix + u"/libexec/explorerqt-portal --backend\n"_s), qPrintable(service));
        QVERIFY(!QRegularExpression(u"@[A-Za-z_]*@"_s).match(service).hasMatch());
        QVERIFY(service.contains(u"Installed by ExplorerQt"_s));
        // the private directory is gone once the action is over
        QCOMPARE(workDirs(), workBefore);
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
        QCOMPARE(readFile(rig.serviceDest()), service.toUtf8());
        QCOMPARE(QFile::permissions(rig.portalDest()) & QFile::WriteGroup, QFileDevice::Permissions());   // 0644
        // Ativar is still one click of the user, and the restart warning appears only then
        QVERIFY(!clickToggle().seen);
        QCOMPARE(Opt::status(rig.sb.dirs).mode, Opt::Mode::Enabled);
        QVERIFY(find<QWidget>(u"portalRestartBox"_s)->isVisibleTo(d));
        QCOMPARE(rig.stub.calls(), 1);
    }

    // (c) Cancelar in the confirmation: pkexec is never called, nothing is left behind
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

    // (d) double click: one call; buttons off while it runs; Cancelar of the request; no process left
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
    // closing the page (the dialog) while pkexec runs: no crash, no stray process, no stray directory
    void closingThePageWhileItRunsLeavesNoProcessAndNoDirectory() {
        Rig rig(false, u"sleep"_s);
        const QStringList workBefore = workDirs();
        auto* d = open(rig.env());
        QVERIFY(d);
        withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
        QTRY_COMPARE(rig.stub.calls(), 1);
        const pid_t pid = rig.stub.recorded(u"pid"_s).trimmed().toInt();
        QVERIFY(pid > 1 && ::kill(pid, 0) == 0);   // it is running
        QVERIFY(workDirs() != workBefore);          // the private directory exists while it runs
        closeDialog();
        QTRY_VERIFY(::kill(pid, 0) != 0);
        QTest::qWait(100);   // a late signal of the dead job must not reach a deleted page
        QCOMPARE(workDirs(), workBefore);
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
        const QStringList hostile = {u"/opt/a b"_s, u"/opt/../etc"_s, u"/opt/a'b"_s, u"/opt/a\"b"_s, u"/opt/a\nb"_s, u"/opt/a\u202e" u"b"_s, u"/opt/a$b"_s, u"/opt/a;b"_s,
                                     u"/opt/a%b"_s, u"/opt/a`b`"_s, u"/opt/a\tb"_s, u"relative/x"_s, QString(), u"/opt/a\\b"_s, u"/opt/é"_s, u"/opt/a\nExec=/x"_s};
        for(const QString& prefix : hostile) {
            QVERIFY2(!Elev::prefixIsValid(prefix), qPrintable(prefix));
            QVERIFY2(!Elev::render(kSrc + u"/packaging/portal"_s, prefix).ok, qPrintable(prefix));
        }
        for(const QString& ok : {u"/opt/explorerqt"_s, u"/home/u/.local/opt/explorerqt/current"_s, u"/a_b.c-d/x"_s, u"/opt/explorerqt/"_s})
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
    // (a) the rendered content is checked BEFORE elevating: a template with anything beyond the expected lines is refused
    void theRenderedContentIsCheckedBeforeElevating() {
        Rig rig;
        const QString dir = rig.sb.prefix + u"/share/explorerqt/portal"_s;
        const QByteArray good = readFile(dir + u"/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s);
        QVERIFY(Elev::render(dir, rig.sb.prefix).ok);
        const QList<QPair<QByteArray, QString>> bad = {
            {good + "ExecStartPost=/bin/touch /tmp/x\n", u"extra key"_s},
            {good + "Exec=/tmp/evil --backend\n", u"second Exec"_s},
            {QByteArray(good).replace("Installed by ExplorerQt", "Installed by somebody"), u"marker"_s},
            {QByteArray(good).replace("@PREFIX@", "@PREFIX@ extra"), u"blank in Exec"_s},
            {QByteArray(good) + "@OTHER@\n", u"unexpanded variable"_s},
            {QByteArray(good).replace("--backend", "--backend --evil"), u"extra argument"_s},
            {good + "# \xe2\x80\xae hidden\n", u"bidi override in a comment"_s},
            {good + "# ok\r\nx\n", u"CR"_s},
        };
        for(const auto& b : bad) {
            QVERIFY(writeFile(dir + u"/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s, b.first));
            QVERIFY2(!Elev::render(dir, rig.sb.prefix).ok, qPrintable(b.second));
        }
        writeFile(dir + u"/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s, good);
        const QByteArray portal = readFile(dir + u"/explorerqt.portal"_s);
        writeFile(dir + u"/explorerqt.portal"_s, portal + "UseIn=gnome\n");   // a key that would make the backend compete with gtk
        QVERIFY(!Elev::render(dir, rig.sb.prefix).ok);
        writeFile(dir + u"/explorerqt.portal"_s, portal);
        QVERIFY(Elev::render(dir, rig.sb.prefix).ok);
        // a page whose templates are tampered offers nothing
        writeFile(dir + u"/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s, good + "ExecStartPost=/bin/touch /tmp/x\n");
        auto* d = open(rig.env());
        QVERIFY(d);
        QVERIFY(!buttonShown("portalInstallSystem"));
        button("portalInstallSystem")->click();
        QCOMPARE(rig.stub.calls(), 0);
    }

    // the ROOT side: the constant script (run here as the user against a sandbox root) refuses what the app did not render, even if the file is
    // swapped after the confirmation (a link to a secret, another prefix, an extra line)
    void theRootScriptRefusesAFileSwappedAfterTheConfirmation() {
        struct Swap { QString name; QString script; };
        QTemporaryDir canaryDir{QDir::tempPath() + u"/pp-XXXXXX"_s};
        const QString canary = canaryDir.path() + u"/secret"_s;
        QVERIFY(writeFile(canary, "root-only-canary-text\nInstalled by ExplorerQt\n"));   // even WITH the marker: its lines are not ours
        const QList<Swap> swaps = {
            {u"portal -> link to a secret"_s, u"rm -f \"$1\"; ln -s '"_s + canary + u"' \"$1\"\n"_s},
            {u"service -> link to a secret"_s, u"rm -f \"$2\"; ln -s '"_s + canary + u"' \"$2\"\n"_s},
            {u"service -> other prefix"_s, u"sed -i 's#^Exec=.*#Exec=/tmp/evil/libexec/explorerqt-portal --backend#' \"$2\"\n"_s},
            {u"service -> extra line"_s, u"printf 'ExecStartPost=/bin/touch /tmp/x\\n' >> \"$2\"\n"_s},
            {u"portal -> competes with gtk"_s, u"printf 'UseIn=gnome\\n' >> \"$1\"\n"_s},
            {u"service -> no marker"_s, u"sed -i 's/Installed by ExplorerQt/Installed by x/' \"$2\"\n"_s},
        };
        for(const Swap& sw : swaps) {
            Rig rig;
            rig.stub.setSwap(sw.script);
            const auto rootBefore = snapshot(rig.sb.root);
            auto* d = open(rig.env());
            QVERIFY(d);
            withButton([&] { QTest::mouseClick(button("portalInstallSystem"), Qt::LeftButton); }, u"Instalar"_s);
            const QString result = waitForResult();
            QVERIFY2(result.startsWith(u"Falhou: o conteúdo dos arquivos mudou antes de ser gravado"_s), qPrintable(sw.name + u": "_s + result));
            QCOMPARE(difference(rootBefore, snapshot(rig.sb.root)), QStringList());   // nothing written: neither file, nor the canary copied
            QVERIFY2(!QFileInfo::exists(rig.portalDest()) && !QFileInfo::exists(rig.serviceDest()), qPrintable(sw.name));
            closeDialog();
        }
    }
    void theRootScriptAndTheAppAgreeOnWhatAPrefixIs() {
        QTemporaryDir t{QDir::tempPath() + u"/pp-XXXXXX"_s};
        const QString root = t.path() + u"/sys"_s;
        const QString dir = t.path() + u"/src"_s;
        QDir().mkpath(root);
        const QStringList prefixes = {u"/opt/explorerqt"_s, u"/home/u/.local/opt/explorerqt/current"_s, u"/a_b.c-d/x"_s, u"/opt/a b"_s, u"/opt/../etc"_s, u"/opt/a'b"_s,
                                      u"/opt/a\nb"_s, u"/opt/a\u202e" u"b"_s, u"/opt/a$b"_s, u"/opt/a;b"_s, u"rel/x"_s, u"/opt/a\tb"_s, u"/opt/é"_s, u"/a/b/"_s};
        for(const QString& prefix : prefixes) {
            // files with the Exec of THIS prefix (the app would never render a hostile one: build them by hand)
            QByteArray service = readFile(kSrc + u"/packaging/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s);
            service.replace("@PREFIX@", prefix.toUtf8());
            QVERIFY(writeFile(dir + u"/p"_s, readFile(kSrc + u"/packaging/portal/explorerqt.portal"_s)));
            QVERIFY(writeFile(dir + u"/s"_s, service));
            const int rc = runScript(root, dir + u"/p"_s, dir + u"/s"_s, prefix);
            QVERIFY2((rc == 0) == Elev::prefixIsValid(prefix) && (Elev::prefixIsValid(prefix) || rc != 0), qPrintable(prefix + u" rc=%1"_s.arg(rc)));
            if(rc == 0) {
                QVERIFY(QFileInfo::exists(root + u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s));
                QFile::remove(root + u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s);
                QFile::remove(root + u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s);
            } else {
                QVERIFY2(!QFileInfo::exists(root + u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s) && !QFileInfo::exists(root + u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s), qPrintable(prefix));
            }
        }
        // a script call with a prefix different from the file's Exec= is refused too
        QByteArray service = readFile(kSrc + u"/packaging/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s);
        service.replace("@PREFIX@", "/opt/one");
        QVERIFY(writeFile(dir + u"/s"_s, service));
        QCOMPARE(runScript(root, dir + u"/p"_s, dir + u"/s"_s, u"/opt/two"_s), Elev::kContentRefused);
        QVERIFY(!QFileInfo::exists(root + u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s));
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
        QCOMPARE(rig.stub.argv(), (QStringList{u"--disable-internal-agent"_s, u"/usr/bin/rm"_s, u"-f"_s, u"--"_s, u"/usr/share/xdg-desktop-portal/portals/explorerqt.portal"_s,
                                               u"/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"_s}));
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
        // Space on it opens the confirmation (Cancelar by default): from the keyboard, still nothing happens without a second decision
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
            QVERIFY2(seen.text.contains(u"plain text files"_s) && seen.text.contains(u"click Turn on"_s) && seen.text.contains(u"/usr/bin/sh"_s), qPrintable(seen.text));
            QVERIFY2(seen.info.startsWith(u"Files that will be written:\n"_s) && seen.info.contains(u"The .service file points to "_s), qPrintable(seen.info));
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
                                   {u"rc3"_s, u"Failed: the contents of the files changed before they were written"_s},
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
            QVERIFY2(seen.info.startsWith(u"Files that will be removed:\n"_s) && seen.text.contains(u"/usr/bin/rm"_s) && seen.text.contains(u"portals.conf"_s), qPrintable(seen.text + seen.info));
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
            {   Rig rig;   // templates that cannot be used
                const QString dir = rig.sb.prefix + u"/share/explorerqt/portal"_s;
                writeFile(dir + u"/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s, readFile(dir + u"/org.freedesktop.impl.portal.desktop.explorerqt.service.in"_s) + "ExecStartPost=/bin/touch /tmp/x\n");
                QVERIFY(open(rig.env()));
                sweep(u"templates"_s);
                QVERIFY2(labelText(u"portalFilesText"_s).contains(u"can't be used. Reinstall ExplorerQt."_s), qPrintable(labelText(u"portalFilesText"_s)));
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
                                  "Cancelado: ninguém respondeu à janela de senha a tempo. O estado acima mostra o que existe agora."}) {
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
