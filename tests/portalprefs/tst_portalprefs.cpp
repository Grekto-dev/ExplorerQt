// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Lote FD-9: a página «Usar este diálogo em outros aplicativos» das Preferências (opt-in do portal de arquivos). Tudo roda com HOME/XDG privados e com os
// diretórios do módulo ExplorerPortalOptIn apontados para um sandbox; o teste compara a árvore inteira antes/depois de cada ação para provar que nada é
// gravado fora do que o módulo grava (o portals.conf privado e o registro), que nada é gravado antes de «Ativar» e que o programa nunca toca nos
// «arquivos do sistema» (que ele só mostra como comando).
//   PORTALPREFS_SHOTS=<dir>  grava uma captura de cada estado (claro/escuro) para olhar com os próprios olhos.
#include "application.h"
#include "explorermessagebox.h"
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
#include <QTimer>
#include <QtTest>

#include <unistd.h>
#include <functional>
#include <cmath>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace Opt = ExplorerPortalOptIn;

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
    ExplorerPortalPage::Environment environment() const { return {dirs, appDir}; }
};

bool showAndWait(QWidget* w) {
    w->show();
    const bool ok = QTest::qWaitForWindowExposed(w);
    QTest::qWait(80);   // fonts / palette events rebuild panels in the first ~80 ms of a show
    return ok;
}

struct BoxSeen {
    bool seen = false;
    QString text, info;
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
    enum class State { MissingFiles, MissingScript, Ready, JustEnabled, EnabledOpened, ModifiedByOthers };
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
        QVERIFY2(text.contains(u"nunca usa sudo"_s) && text.contains(u"/usr"_s), qPrintable(text));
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
        auto* d = open({sb.dirs, version + u"/libexec"_s});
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

    // ---- theme / DPR / font: every state is legible and every text fits (the CTest entries run this at DPR 1/1.5/2 x font 1/1.2/1.5)
    void textFitMatrix() {
        QStringList problems;
        for(bool dark : {true, false}) {
            setScheme(dark);
            for(State s : {State::MissingFiles, State::MissingScript, State::Ready, State::JustEnabled, State::EnabledOpened, State::ModifiedByOthers}) {
                Sandbox sb({}, s != State::MissingFiles && s != State::MissingScript, s != State::MissingScript);
                prepare(sb, s);
                auto* d = open(sb.environment());
                const QString tag = QStringLiteral("page %1 %2").arg(int(s)).arg(dark ? u"dark"_s : u"light"_s);
                if(!d) { problems << tag + u" not exposed"_s; continue; }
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
        Sandbox sb({}, false);
        auto* d = open(sb.environment());
        QVERIFY(d);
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
