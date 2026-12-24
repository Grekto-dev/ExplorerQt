// SPDX-License-Identifier: GPL-2.0-or-later
// Right-click menus of This PC, one layout per kind of item (order measured on Windows 11), and what their rows DO. Everything that could
// touch a disk runs against stand-ins: a fake drive source, a fake /etc, /sys and udev tree, a fake gnome-disks in a private PATH and a
// fake UDisks2 service on the private session bus. No real volume is ever queried or changed.
#include "application.h"
#include "explorerchrome.h"
#include "explorercomputerpage.h"
#include "explorercontextmenu.h"
#include "explorerlibraries.h"
#include "explorervolumeactions.h"
#include "launcher.h"
#include "mainwindow.h"
#include "tabpage.h"

#include <libfm-qt6/core/folder.h>

#include <QClipboard>
#include <QContextMenuEvent>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QWidgetAction>

#include <cmath>
#include <memory>

using namespace PCManFM;

namespace {

class FakeSource : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    QStringList ejected, opened;
    int refreshCalls = 0;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override { ++refreshCalls; Q_EMIT changed(); }
    void open(const QString& id, std::function<void(const QString&, const QString&)> done) override { opened << id; done(QString(), QString()); }
    void eject(const QString& id) override { ejected << id; }
    void setActive(bool) override {}
};

// org.freedesktop.UDisks2, as far as the label rename goes
class FakeUDisks : public QDBusVirtualObject {
public:
    QStringList calls;       // "ResolveDevice /dev/sdb1", "SetLabel /org/.../sdb1 NEW"
    QString error;           // D-Bus error name SetLabel answers with (empty: success)
    QString uuid;            // what Block.IdUUID answers (empty: the fixture's "uuid-<device>")
    bool interactive = false;
    QString introspect(const QString&) const override { return QString(); }
    bool handleMessage(const QDBusMessage& m, const QDBusConnection& c) override {
        if(m.member() == QLatin1String("ResolveDevice")) {
            QVariantMap spec;
            m.arguments().at(0).value<QDBusArgument>() >> spec;
            const QString device = spec.value(QStringLiteral("path")).toString();
            calls << QStringLiteral("ResolveDevice ") + device;
            const QList<QDBusObjectPath> found{QDBusObjectPath(QStringLiteral("/org/freedesktop/UDisks2/block_devices/") + device.section(QLatin1Char('/'), -1))};
            c.send(m.createReply(QVariant::fromValue(found)));
            return true;
        }
        if(m.member() == QLatin1String("Get") && m.arguments().value(1).toString() == QLatin1String("IdUUID")) {
            const QString id = uuid.isEmpty() ? QStringLiteral("uuid-") + m.path().section(QLatin1Char('/'), -1) : uuid;
            c.send(m.createReply(QVariant::fromValue(QDBusVariant(id))));
            return true;
        }
        if(m.member() == QLatin1String("SetLabel")) {
            interactive = m.isInteractiveAuthorizationAllowed();
            calls << QStringLiteral("SetLabel %1 %2").arg(m.path(), m.arguments().value(0).toString());
            c.send(error.isEmpty() ? m.createReply() : m.createErrorReply(error, QStringLiteral("refused by the test")));
            return true;
        }
        return false;
    }
};

void writeFile(const QString& path, const QByteArray& data, bool executable = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) qFatal("cannot write %s", qPrintable(path));
    f.write(data);
    f.close();
    if(executable) f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

ExplorerDriveEntry drive(const char* id, const QString& name, ExplorerDriveEntry::Kind kind, const char* device, bool mounted = true) {
    ExplorerDriveEntry e;
    e.id = QString::fromLatin1(id);
    e.name = name;
    e.label = name;
    e.kind = kind;
    e.device = QString::fromLatin1(device);
    e.mounted = mounted;
    if(mounted) e.uri = QStringLiteral("file:///tmp/p17m/") + e.id;
    e.total = 1LL << 30;
    e.free = 1LL << 29;
    return e;
}

QList<ExplorerDriveEntry> fixture() {
    QList<ExplorerDriveEntry> l;
    auto system = drive("sys", QStringLiteral("Sistema"), ExplorerDriveEntry::Fixed, "/dev/sda2");
    system.system = true;
    system.uri = QStringLiteral("file:///");
    l << system;
    l << drive("data", QStringLiteral("Dados"), ExplorerDriveEntry::Fixed, "/dev/sdb1");           // ext4, mounted
    auto usb = drive("usb", QStringLiteral("Pendrive"), ExplorerDriveEntry::Removable, "/dev/sdc1");  // vfat, mounted
    usb.canEject = true;
    l << usb;
    auto off = drive("off", QStringLiteral("Desmontado"), ExplorerDriveEntry::Removable, "/dev/sdd1", false);  // vfat, not mounted
    off.canEject = true;
    l << off;
    l << drive("tab", QStringLiteral("Arquivo"), ExplorerDriveEntry::Fixed, "/dev/sde1");           // ext4, listed in fstab
    auto cd = drive("cd", QStringLiteral("Disco"), ExplorerDriveEntry::Optical, "/dev/sr0");
    cd.canEject = true;
    l << cd;
    auto empty = drive("nocd", QStringLiteral("Unidade de CD"), ExplorerDriveEntry::Optical, "/dev/sr1", false);
    empty.label.clear();
    empty.canEject = true;
    l << empty;
    auto net = drive("net", QStringLiteral("share em host"), ExplorerDriveEntry::Network, "");
    net.canDisconnect = true;
    l << net;
    return l;
}

QStringList texts(QMenu* m) {
    QStringList out;
    for(QAction* a : m->actions()) {
        if(qobject_cast<QWidgetAction*>(a)) continue;   // the icon row
        out << (a->isSeparator() ? QStringLiteral("-") : QString(a->text()).remove(QLatin1Char('&')));
    }
    return out;
}

QAction* row(QMenu* m, const char* objectName) { return m->findChild<QAction*>(QString::fromLatin1(objectName), Qt::FindDirectChildrenOnly); }

// the icon row of a modern menu: "menuCopy", "menuRename(off)"
QStringList iconRow(QMenu* m) {
    QStringList out;
    QMetaObject::invokeMethod(m, "aboutToShow");
    for(QAction* a : m->actions()) {
        auto* wa = qobject_cast<QWidgetAction*>(a);
        if(!wa || !wa->defaultWidget()) continue;
        for(QToolButton* b : wa->defaultWidget()->findChildren<QToolButton*>())
            out << b->objectName() + (b->isEnabled() ? QString() : QStringLiteral("(off)"));
    }
    return out;
}

QStringList S(std::initializer_list<const char*> l) {
    QStringList out;
    for(const char* s : l) out << QString::fromUtf8(s);
    return out;
}

// WCAG contrast ratio
double contrast(QRgb a, QRgb b) {
    const auto lum = [](QRgb c) {
        const auto lin = [](int v) { const double s = v / 255.0; return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); };
        return 0.2126 * lin(qRed(c)) + 0.7152 * lin(qGreen(c)) + 0.0722 * lin(qBlue(c));
    };
    const double x = lum(a), y = lum(b);
    return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}

// How well the selected text of a line edit reads: the best contrast of a pixel of the selection against the selection's own colour.
double selectionContrast(QLineEdit* edit) {
    const QImage image = edit->grab().toImage().convertToFormat(QImage::Format_RGB32);
    const auto commonest = [&image](const QRect& r) {
        QHash<QRgb, int> n;
        for(int y = r.top(); y <= r.bottom(); ++y)
            for(int x = r.left(); x <= r.right(); ++x) ++n[image.pixel(x, y)];
        QRgb best = 0;
        for(auto it = n.cbegin(); it != n.cend(); ++it) if(it.value() > n.value(best)) best = it.key();
        return best;
    };
    const QRect inner = image.rect().adjusted(3, 3, -3, -3);
    const QRgb ground = commonest(inner);
    QRect block;
    for(int y = inner.top(); y <= inner.bottom(); ++y)
        for(int x = inner.left(); x <= inner.right(); ++x) if(image.pixel(x, y) != ground) block |= QRect(x, y, 1, 1);
    if(block.isEmpty()) return 0;
    const QRgb selection = commonest(block);
    double best = 0;
    for(int y = block.top() + 1; y < block.bottom(); ++y)
        for(int x = block.left() + 1; x < block.right(); ++x) best = qMax(best, contrast(image.pixel(x, y), selection));
    return best;
}

// the application's launcher, recording which folder it was asked to open
class RecordingLauncher : public Launcher {
public:
    QStringList folders;
protected:
    bool openFolder(GAppLaunchContext*, const Fm::FileInfoList& infos, Fm::GErrorPtr&) override {
        for(const auto& info : infos) folders << QString::fromUtf8(info->path().toString().get());
        return true;
    }
};

}  // namespace

class VolumeMenuTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QByteArray path_;
    FakeSource* source = nullptr;
    ExplorerComputerPage* page = nullptr;
    FakeUDisks udisks_;
    QStringList pinned_, terminals_, properties_;
    int stolen_ = 0;   // window shortcuts that fired instead of the page's own key

    QString root() const { return dir_.path() + QStringLiteral("/root"); }
    QString toolLog() const { return dir_.path() + QStringLiteral("/gnome-disks.argv"); }
    QString desktop() const { return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation); }

    void block(const QString& name, int minor, const QByteArray& type, const QByteArray& label) {
        writeFile(root() + QStringLiteral("/sys/class/block/%1/dev").arg(name), "8:" + QByteArray::number(minor) + "\n");
        writeFile(root() + QStringLiteral("/sys/class/block/%1/size").arg(name), "2097152\n");
        writeFile(root() + QStringLiteral("/run/udev/data/b8:%1").arg(minor), "E:ID_FS_TYPE=" + type + "\nE:ID_FS_LABEL_ENC=" + label + "\nE:ID_FS_UUID=uuid-" + name.toLatin1() + "\n");
    }
    std::unique_ptr<QMenu> menu(const char* id, bool classic, bool shift = false) {
        return std::unique_ptr<QMenu>(page->buildContextMenu(QString::fromLatin1(id), classic, shift));
    }
    void select(const QStringList& ids) {
        for(int i = 0; i < ids.size(); ++i)
            QTest::mouseClick(page->viewport(), Qt::LeftButton, i ? Qt::ControlModifier : Qt::NoModifier, page->tileRect(ids.at(i)).center());
    }
    // another stick in the same slot: /dev/sdb1 is now a different file system
    void swapDisk(const QString& uuid) {
        writeFile(root() + QStringLiteral("/run/udev/data/b8:17"), "E:ID_FS_TYPE=ext4\nE:ID_FS_LABEL_ENC=Dados\nE:ID_FS_UUID=" + uuid.toLatin1() + "\n");
    }
    static bool haveBus() { return QDBusConnection::sessionBus().isConnected(); }

    // real mouse events through the window system path (the click gives the focus, as in the application)
    QPoint inWindow(const QPoint& vp) const { return page->viewport()->mapTo(page->window(), vp); }
    void press(const QPoint& vp, Qt::MouseButton b = Qt::LeftButton) { QTest::mousePress(page->windowHandle(), b, Qt::NoModifier, inWindow(vp)); }
    void moveTo(const QPoint& vp) { QTest::mouseMove(page->windowHandle(), inWindow(vp)); }
    void release(const QPoint& vp, Qt::MouseButton b = Qt::LeftButton) { QTest::mouseRelease(page->windowHandle(), b, Qt::NoModifier, inWindow(vp)); }
    QRect tile(const char* id) const { return page->tileRect(QString::fromLatin1(id)); }
    // empty background right of the first row (4 tiles per row at this width)
    QPoint blank() const { return QPoint(page->viewport()->width() - 20, tile("data").center().y()); }
    // between "tab" and "data": a drag from blank() to here touches "data" and "off" and the pointer never enters a tile
    QPoint gapLeftOfData() const { return QPoint(tile("data").left() - 2, tile("data").center().y()); }
    void dragOverDataAndOff() { press(blank()); moveTo(gapLeftOfData()); release(gapLeftOfData()); }
    void typeNewLabel(const char* id, const QString& label) {
        QVERIFY(page->startRename(QString::fromLatin1(id)));
        QTest::keyClicks(page->renameEditor(), label);
    }
    QStringList setLabelCalls() const { return udisks_.calls.filter(QStringLiteral("SetLabel")); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        block(QStringLiteral("sda2"), 2, "ext4", "Sistema");
        block(QStringLiteral("sdb1"), 17, "ext4", "Dados");
        block(QStringLiteral("sdc1"), 33, "vfat", "PEN\\x20DRIVE");
        block(QStringLiteral("sdd1"), 49, "vfat", "OFF");
        block(QStringLiteral("sde1"), 65, "ext4", "Arquivo");
        writeFile(root() + QStringLiteral("/etc/fstab"), "# test\nUUID=uuid-sda2 / ext4 defaults 0 1\nUUID=uuid-sde1 /srv/arquivo ext4 noauto 0 2\n");
        writeFile(dir_.path() + QStringLiteral("/bin/gnome-disks"), "#!/bin/sh\nprintf '%s\\n' \"$@\" > '" + QFile::encodeName(toolLog()) + "'\n", true);
        path_ = qgetenv("PATH");
        ExplorerVolume::setSystemRootForTests(root());
        if(haveBus()) {
            QDBusConnection server = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("fake-udisks"));
            QVERIFY(server.registerVirtualObject(QStringLiteral("/org/freedesktop/UDisks2"), &udisks_, QDBusConnection::SubPath));
            QVERIFY(server.registerService(QStringLiteral("org.freedesktop.UDisks2")));
            QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("udisks-client"));
            ExplorerVolume::setBusForTests(QStringLiteral("udisks-client"));
        }
        else ExplorerVolume::setBusForTests(QStringLiteral("no-such-bus"));   // never the system bus
    }
    void init() {
        qputenv("PATH", QByteArray(QFile::encodeName(dir_.path() + QStringLiteral("/bin")) + ":" + path_));
        QFile::remove(toolLog());
        udisks_.calls.clear();
        udisks_.error.clear();
        udisks_.uuid.clear();
        swapDisk(QStringLiteral("uuid-sdb1"));
        pinned_.clear(); terminals_.clear(); properties_.clear();
        source = new FakeSource;
        source->list = fixture();
        page = new ExplorerComputerPage(source);
        source->setParent(page);
        page->togglePin = [this](const QString& uri) { pinned_ << uri; };
        page->isPinned = [](const QString&) { return false; };
        page->showProperties = [this](const QString& uri) { properties_ << uri; };
        page->openTerminal = [this](const QString& uri) { terminals_ << uri; };
        // the window of the application binds these keys to actions of the file list: on This PC they belong to the page
        stolen_ = 0;
        for(const QKeySequence& keys : {QKeySequence(Qt::Key_F2), QKeySequence(Qt::CTRL | Qt::Key_C), QKeySequence(Qt::ALT | Qt::Key_Return)}) {
            auto* a = new QAction(page);
            a->setShortcut(keys);
            connect(a, &QAction::triggered, this, [this] { ++stolen_; });
            page->addAction(a);
        }
        page->resize(1262, 684);
        page->show();
        QVERIFY(QTest::qWaitForWindowExposed(page));
        page->activateWindow();
        page->setFocus();
        QVERIFY(QTest::qWaitForWindowActive(page));
    }
    void cleanup() { delete page; page = nullptr; source = nullptr; qputenv("PATH", path_); }
    void cleanupTestCase() { ExplorerVolume::setSystemRootForTests(QString()); }

    void probeReadsFstabAndUdev() {
        const auto usb = ExplorerVolume::probe(QStringLiteral("/dev/sdc1"), QStringLiteral("/media/x/PEN DRIVE"));
        QCOMPARE(usb.fsType, QStringLiteral("vfat"));
        QCOMPARE(usb.label, QStringLiteral("PEN DRIVE"));
        QCOMPARE(usb.size, qint64(1) << 30);
        QVERIFY(!usb.system && !usb.inFstab && !ExplorerVolume::canRename(usb));   // FAT is renamed unmounted only
        QVERIFY(ExplorerVolume::canRename(ExplorerVolume::probe(QStringLiteral("/dev/sdc1"), QString())));
        const auto listed = ExplorerVolume::probe(QStringLiteral("/dev/sde1"), QString());
        QVERIFY(listed.inFstab && !ExplorerVolume::canRename(listed) && !ExplorerVolume::canFormat(listed));
        const auto system = ExplorerVolume::probe(QStringLiteral("/dev/sda2"), QStringLiteral("/"));
        QVERIFY(system.system && !ExplorerVolume::canRename(system) && !ExplorerVolume::canFormat(system));
        QVERIFY(!ExplorerVolume::openFormatTool(system));
        QVERIFY(!ExplorerVolume::canRename(ExplorerVolume::probe(QStringLiteral("/dev/zz9"), QString())));   // unknown file system
    }

    void modernMenusFollowTheMeasuredOrderPerKind() {
        const auto check = [this](const char* id, const QStringList& rows, const QStringList& buttons) {
            const auto m = menu(id, false);
            QCOMPARE(texts(m.get()), rows);
            QCOMPARE(iconRow(m.get()), buttons);
        };
        const char* open = "Abrir"; const char* tab = "Abrir em nova guia"; const char* win = "Abrir em nova janela";
        const char* pin = "Fixar no Acesso rápido"; const char* prop = "Propriedades"; const char* more = "Mostrar mais opções";
        check("sys", S({open, tab, win, pin, prop, "-", more}), S({"menuCopy(off)", "menuRename(off)"}));
        check("data", S({open, tab, win, "Formatar…", pin, prop, "-", more}), S({"menuCopy", "menuRename"}));
        check("usb", S({open, tab, win, "Formatar…", "Ejetar", pin, prop, "-", more}), S({"menuCopy", "menuRename(off)"}));
        check("off", S({open, tab, win, "Formatar…", "Ejetar", prop, "-", more}), S({"menuRename"}));
        check("tab", S({open, tab, win, pin, prop, "-", more}), S({"menuCopy", "menuRename(off)"}));
        check("cd", S({open, tab, win, "Ejetar", pin, prop, "-", more}), S({"menuCopy"}));
        check("nocd", S({"Ejetar", "-", more}), S({}));
        check("net", S({open, tab, win, "Desconectar-se", pin, prop, "-", more}), S({"menuCopy"}));
    }

    void classicMenusFollowTheMeasuredOrderPerKind() {
        const char* open = "Abrir"; const char* tab = "Abrir em nova guia"; const char* win = "Abrir em nova janela";
        const char* pin = "Fixar no Acesso rápido"; const char* prop = "Propriedades"; const char* link = "Criar atalho"; const char* ren = "Renomear";
        QCOMPARE(texts(menu("sys", true).get()), S({open, tab, win, pin, "-", "Copiar", "-", link, ren, "-", prop}));
        QVERIFY(!row(menu("sys", true).get(), "explorerComputerRename")->isEnabled());
        QVERIFY(!row(menu("sys", true).get(), "explorerComputerCopy")->isEnabled());
        QCOMPARE(texts(menu("data", true).get()), S({open, tab, win, pin, "-", "Formatar…", "-", "Copiar", "-", link, ren, "-", prop}));
        QCOMPARE(texts(menu("usb", true).get()), S({open, tab, win, pin, "-", "Formatar…", "Ejetar", "-", "Copiar", "-", link, ren, "-", prop}));
        QCOMPARE(texts(menu("cd", true).get()), S({open, tab, win, pin, "-", "Ejetar", "-", "Copiar", "-", link, "-", prop}));
        QCOMPARE(texts(menu("net", true).get()), S({open, tab, win, pin, "-", "Desconectar-se", "-", "Copiar", "-", link, "-", prop}));
    }

    void withoutADiskToolThereIsNoFormatRow() {
        qputenv("PATH", QFile::encodeName(dir_.path() + QStringLiteral("/nothing-here")));
        QVERIFY(!row(menu("data", false).get(), "explorerComputerFormat"));
        QVERIFY(!row(menu("data", true).get(), "explorerComputerFormat"));
    }

    void shiftAddsTheTerminalToTheClassicMenu() {
        QVERIFY(!row(menu("data", true).get(), "explorerComputerTerminal"));
        QVERIFY(!row(menu("data", false).get(), "explorerComputerTerminal"));
        // a real Shift + right click: the classic menu opens directly
        QStringList seen;
        page->setMenuExecutor([&](QMenu* m, const QPoint&) {
            seen = texts(m);
            if(QAction* a = row(m, "explorerComputerTerminal")) a->trigger();
            m->deleteLater();
        });
        const QPoint at = page->tileRect(QStringLiteral("data")).center();
        QContextMenuEvent event(QContextMenuEvent::Mouse, at, page->viewport()->mapToGlobal(at), Qt::ShiftModifier);
        QApplication::sendEvent(page->viewport(), &event);
        QCOMPARE(seen.mid(3, 3), S({"Fixar no Acesso rápido", "Abrir no Terminal", "-"}));
        QCOMPARE(terminals_, QStringList{QStringLiteral("file:///tmp/p17m/data")});
    }

    void aSelectionOfSeveralHasTheShortListsAndActsOnAll() {
        select({QStringLiteral("data"), QStringLiteral("usb")});
        QCOMPARE(page->selectedIds().size(), 2);
        const auto modern = menu("usb", false);
        QCOMPARE(texts(modern.get()), S({"Abrir", "Abrir em nova janela", "Fixar no Acesso rápido", "-", "Mostrar mais opções"}));
        QCOMPARE(iconRow(modern.get()), QStringList());
        const auto classic = menu("usb", true);
        QCOMPARE(texts(classic.get()), S({"Abrir", "Abrir em nova janela", "Fixar no Acesso rápido", "-", "Criar atalho"}));
        row(classic.get(), "explorerComputerPin")->trigger();
        QCOMPARE(pinned_, (QStringList{QStringLiteral("file:///tmp/p17m/data"), QStringLiteral("file:///tmp/p17m/usb")}));
        QSignalSpy open(page, &ExplorerComputerPage::openRequested);
        row(classic.get(), "explorerComputerNewWindow")->trigger();
        QCOMPARE(open.size(), 2);
        QCOMPARE(open.at(0).at(0).toString(), QStringLiteral("file:///tmp/p17m/data"));
        QCOMPARE(open.at(1).at(0).toString(), QStringLiteral("file:///tmp/p17m/usb"));
        QCOMPARE(open.at(1).at(1).toInt(), int(ExplorerComputerPage::OpenTarget::NewWindow));
        QDir(desktop()).removeRecursively();
        row(classic.get(), "explorerComputerShortcut")->trigger();
        QCOMPARE(QDir(desktop()).entryList(QDir::Files).size(), 2);
    }

    void createShortcutWritesALinkAndNeverOverwrites() {
        QDir(desktop()).removeRecursively();
        QVERIFY(QDir().mkpath(desktop()));
        const QString taken = desktop() + QStringLiteral("/Dados - Atalho.desktop");
        writeFile(taken, "mine\n");
        row(menu("data", true).get(), "explorerComputerShortcut")->trigger();
        QFile old(taken);
        QVERIFY(old.open(QIODevice::ReadOnly));
        QCOMPARE(old.readAll(), QByteArray("mine\n"));
        QFile made(desktop() + QStringLiteral("/Dados - Atalho (2).desktop"));
        QVERIFY(made.open(QIODevice::ReadOnly));
        const QByteArray body = made.readAll();
        QVERIFY(body.contains("Type=Link\n"));
        QVERIFY(body.contains("URL=file:///tmp/p17m/data\n"));
        QVERIFY(body.contains("Icon=drive-harddisk\n"));
    }

    // What the double click on the shortcut does: the folder opens, without the "Open / Execute / Cancel" question.
    void theShortcutOfADiskOpensItDirectly() {
        QDir(desktop()).removeRecursively();
        const QString disk = dir_.path() + QStringLiteral("/the-disk");
        QVERIFY(QDir().mkpath(disk));
        for(ExplorerDriveEntry& e : source->list) if(e.id == QLatin1String("data")) e.uri = QUrl::fromLocalFile(disk).toString();
        source->refresh();
        row(menu("data", true).get(), "explorerComputerShortcut")->trigger();
        const QString shortcut = desktop() + QStringLiteral("/Dados - Atalho.desktop");
        QTRY_VERIFY(QFile::exists(shortcut));
        int asked = 0;
        QTimer watch;
        connect(&watch, &QTimer::timeout, this, [this, &asked] {   // libfm's box is modeless: any dialog on screen counts
            for(QWidget* w : QApplication::topLevelWidgets())
                if(auto* box = qobject_cast<QDialog*>(w); box && box->isVisible() && box != page->window()) { ++asked; box->reject(); }
        });
        watch.start(20);
        RecordingLauncher launcher;
        launcher.launchPaths(nullptr, {Fm::FilePath::fromLocalPath(QFile::encodeName(shortcut).constData())});
        QTRY_VERIFY_WITH_TIMEOUT(!launcher.folders.isEmpty() || asked, 5000);
        QVERIFY2(asked == 0, "the shortcut of a disk asks whether to open or execute it");
        QCOMPARE(launcher.folders, QStringList{disk});
        // only for a link: an executable entry that runs a command still asks
        const QString program = desktop() + QStringLiteral("/program.desktop");
        writeFile(program, "[Desktop Entry]\nType=Application\nName=P\nExec=true\n");
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        launcher.launchPaths(nullptr, {Fm::FilePath::fromLocalPath(QFile::encodeName(program).constData())});
        QTRY_COMPARE_WITH_TIMEOUT(asked, 1, 5000);
    }

    // The shortcut goes to the Desktop of the libraries (moved in Preferences), never over a file, and no missing folder is invented.
    void theShortcutGoesToTheDesktopLibrary() {
        QDir(desktop()).removeRecursively();
        const QString state = dir_.path() + QStringLiteral("/lib-state"), moved = dir_.path() + QStringLiteral("/moved-desktop");
        QVERIFY(QDir().mkpath(state) && QDir().mkpath(moved));
        writeFile(state + QStringLiteral("/libraries.json"), "{\"version\":1,\"libraries\":{\"desktop\":{\"path\":\"" + QFile::encodeName(moved) + "\"}}}");
        ExplorerLibraries::setDirectoryForTests(state);
        const auto restore = qScopeGuard([] { ExplorerLibraries::setDirectoryForTests(QString()); });
        writeFile(moved + QStringLiteral("/Dados - Atalho.desktop"), "mine\n");
        row(menu("data", true).get(), "explorerComputerShortcut")->trigger();
        QTRY_VERIFY2(QFile::exists(moved + QStringLiteral("/Dados - Atalho (2).desktop")), "the shortcut did not go to the chosen Desktop");
        QVERIFY(!QFile::exists(desktop() + QStringLiteral("/Dados - Atalho.desktop")));
        QFile mine(moved + QStringLiteral("/Dados - Atalho.desktop"));
        QVERIFY(mine.open(QIODevice::ReadOnly));
        QCOMPARE(mine.readAll(), QByteArray("mine\n"));
        // the chosen folder is gone: said, not created
        QDir(moved).removeRecursively();
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        row(menu("data", true).get(), "explorerComputerShortcut")->trigger();
        QTRY_COMPARE(errors.size(), 1);
        QVERIFY(!QFileInfo::exists(moved));
    }

    void formatOpensTheDiskToolOnThatDevice() {
        row(menu("data", false).get(), "explorerComputerFormat")->trigger();
        QTRY_VERIFY(QFile::exists(toolLog()));
        QFile log(toolLog());
        QVERIFY(log.open(QIODevice::ReadOnly));
        QTRY_COMPARE((log.seek(0), log.readAll()), QByteArray("--block-device\n/dev/sdb1\n--format-device\n"));
    }

    void ejectAndDisconnectReachTheSource() {
        row(menu("usb", false).get(), "explorerComputerEject")->trigger();
        row(menu("nocd", false).get(), "explorerComputerEject")->trigger();
        row(menu("net", true).get(), "explorerComputerEject")->trigger();
        QCOMPARE(source->ejected, S({"usb", "nocd", "net"}));
    }

    void copyPutsTheDriveOnTheClipboardButNeverTheSystemRoot() {
        QApplication::clipboard()->clear();
        row(menu("data", true).get(), "explorerComputerCopy")->trigger();
        QVERIFY(QApplication::clipboard()->mimeData()->hasUrls());
        QCOMPARE(QApplication::clipboard()->mimeData()->urls(), QList<QUrl>{QUrl(QStringLiteral("file:///tmp/p17m/data"))});
        QApplication::clipboard()->clear();
        select({QStringLiteral("sys")});
        QTest::keyClick(page, Qt::Key_C, Qt::ControlModifier);
        QVERIFY(!QApplication::clipboard()->mimeData() || !QApplication::clipboard()->mimeData()->hasUrls());
        select({QStringLiteral("data")});
        QTest::keyClick(page, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(stolen_, 0);
        QCOMPARE(QApplication::clipboard()->mimeData()->urls(), QList<QUrl>{QUrl(QStringLiteral("file:///tmp/p17m/data"))});
        QTest::keyClick(page, Qt::Key_Return, Qt::AltModifier);
        QCOMPARE(properties_, QStringList{QStringLiteral("file:///tmp/p17m/data")});
        QCOMPARE(stolen_, 0);
    }

    void propertiesOfAMountedAndOfAnUnmountedVolume() {
        row(menu("data", false).get(), "explorerComputerProperties")->trigger();
        QCOMPARE(properties_, QStringList{QStringLiteral("file:///tmp/p17m/data")});
        row(menu("off", false).get(), "explorerComputerProperties")->trigger();
        auto* box = page->window()->findChild<QWidget*>(QStringLiteral("explorerVolumeProperties"));
        QVERIFY(box && box->isVisible());
        QCOMPARE(box->findChild<QLabel*>(QStringLiteral("volumeDevice"))->text(), QStringLiteral("/dev/sdd1"));
        QCOMPARE(box->findChild<QLabel*>(QStringLiteral("volumeFs"))->text(), QStringLiteral("vfat"));
        QCOMPARE(properties_.size(), 1);
        box->close();
    }

    void f2RenamesTheLabelThroughUDisks() {
        if(!haveBus()) QSKIP("no private session bus (run under dbus-run-session)");
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        select({QStringLiteral("data")});
        QTest::keyClick(page, Qt::Key_F2);
        QLineEdit* editor = page->renameEditor();
        QVERIFY(editor && editor->isVisible());
        QCOMPARE(editor->text(), QStringLiteral("Dados"));
        QCOMPARE(editor->maxLength(), 16);
        QTest::keyClicks(editor, QStringLiteral("Fotos"));
        QTest::keyClick(editor, Qt::Key_Return);
        QVERIFY(!page->renameEditor());
        QTRY_COMPARE(udisks_.calls, (QStringList{QStringLiteral("ResolveDevice /dev/sdb1"),
                                                QStringLiteral("SetLabel /org/freedesktop/UDisks2/block_devices/sdb1 Fotos")}));
        QVERIFY(udisks_.interactive);                 // polkit may ask
        QTRY_COMPARE(source->refreshCalls, 1);
        QCOMPARE(source->opened, QStringList());       // Enter in the editor does not open the drive
        QCOMPARE(errors.size(), 0);
    }

    void escapeCancelsAndARefusalIsReported() {
        if(!haveBus()) QSKIP("no private session bus (run under dbus-run-session)");
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        QVERIFY(page->startRename(QStringLiteral("data")));
        QTest::keyClicks(page->renameEditor(), QStringLiteral("x"));
        QTest::keyClick(page->renameEditor(), Qt::Key_Escape);
        QVERIFY(!page->renameEditor());
        QTest::qWait(100);
        QCOMPARE(udisks_.calls, QStringList());
        udisks_.error = QStringLiteral("org.freedesktop.UDisks2.Error.NotAuthorized");
        QVERIFY(page->startRename(QStringLiteral("off")));
        QTest::keyClicks(page->renameEditor(), QStringLiteral("NOVO"));
        QTest::keyClick(page->renameEditor(), Qt::Key_Return);
        QTRY_COMPARE(errors.size(), 1);
        QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("refused by the test")));
        QCOMPARE(source->refreshCalls, 0);
        // a dismissed authentication dialog says nothing
        udisks_.error = QStringLiteral("org.freedesktop.UDisks2.Error.NotAuthorizedDismissed");
        udisks_.calls.clear();
        QVERIFY(page->startRename(QStringLiteral("off")));
        QTest::keyClicks(page->renameEditor(), QStringLiteral("OUTRO"));
        QTest::keyClick(page->renameEditor(), Qt::Key_Return);
        QTRY_COMPARE(udisks_.calls.size(), 2);
        QTest::qWait(100);
        QCOMPARE(errors.size(), 1);
    }

    // ---- selection rectangle x menus / rename ------------------------------------------------------------------------------
    void aDragWithTheRenameEditorOpenCommitsItAndSelects() {
        if(!haveBus()) QSKIP("no private session bus (run under dbus-run-session)");
        typeNewLabel("data", QStringLiteral("Fotos"));
        press(blank());
        QVERIFY(!page->renameEditor());                      // the press outside confirms the name
        moveTo(gapLeftOfData());
        QVERIFY(!page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), S({"data", "off"}));
        release(gapLeftOfData());
        QVERIFY(page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), S({"data", "off"}));
        QTRY_COMPARE(setLabelCalls(), QStringList{QStringLiteral("SetLabel /org/freedesktop/UDisks2/block_devices/sdb1 Fotos")});
        QTRY_COMPARE(source->refreshCalls, 1);
        QCOMPARE(page->selectedIds(), S({"data", "off"}));   // the rescan after the rename keeps the selection
    }

    void aClickOutsideTheEditorConfirmsAndLeavesNoRectangle_data() {
        QTest::addColumn<int>("button");
        QTest::newRow("left") << int(Qt::LeftButton);
        QTest::newRow("right") << int(Qt::RightButton);
    }
    void aClickOutsideTheEditorConfirmsAndLeavesNoRectangle() {
        if(!haveBus()) QSKIP("no private session bus (run under dbus-run-session)");
        QFETCH(int, button);
        typeNewLabel("data", QStringLiteral("Fotos"));
        press(blank(), Qt::MouseButton(button));
        release(blank(), Qt::MouseButton(button));
        QVERIFY(!page->renameEditor());
        QTRY_COMPARE(setLabelCalls().size(), 1);
        moveTo(tile("sys").center());                        // no button held: nothing follows the pointer
        QVERIFY(page->selectionBandRect().isNull());
        QVERIFY(page->selectedIds().isEmpty());
        QVERIFY(!page->findChild<QTimer*>(QStringLiteral("explorerComputerBandTimer"))->isActive());
    }

    void escapeBelongsToTheEditorOrToTheDragNeverToBoth() {
        if(!haveBus()) QSKIP("no private session bus (run under dbus-run-session)");
        // F2 with the button still down on the background: the editor opens and the pending rectangle is dropped
        press(blank());
        page->setCurrentId(QStringLiteral("data"));
        QTest::keyClick(page, Qt::Key_F2);
        QVERIFY(page->renameEditor());
        page->setCurrentId(QStringLiteral("data"));          // (re)select: the press had cleared the selection
        moveTo(gapLeftOfData());
        QVERIFY(page->selectionBandRect().isNull());
        QTest::keyClick(page->renameEditor(), Qt::Key_Escape);
        QVERIFY(!page->renameEditor());
        QCOMPARE(page->selectedIds(), S({"data"}));
        release(gapLeftOfData());
        // during a drag F2 waits and Esc cancels the rectangle
        select({QStringLiteral("sys")});
        press(blank());
        moveTo(gapLeftOfData());
        QTest::keyClick(page, Qt::Key_F2);
        QVERIFY(!page->renameEditor());
        QTest::keyClick(page, Qt::Key_Escape);
        QVERIFY(page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), S({"sys"}));           // the selection of before the press
        release(gapLeftOfData());
        // after a drag: Esc in the editor cancels the name only
        dragOverDataAndOff();
        QTest::keyClick(page, Qt::Key_F2);                    // two are selected: nothing to rename
        QVERIFY(!page->renameEditor());
        page->setCurrentId(QStringLiteral("data"));
        QTest::keyClick(page, Qt::Key_F2);
        QVERIFY(page->renameEditor());
        QTest::keyClick(page->renameEditor(), Qt::Key_Escape);
        QVERIFY(!page->renameEditor());
        QCOMPARE(page->selectedIds(), S({"data"}));
        QTest::qWait(100);
        QCOMPARE(udisks_.calls, QStringList());
    }

    void keysTheEditorDoesNotUseStayInTheEditor() {
        select({QStringLiteral("data")});
        typeNewLabel("data", QStringLiteral("Fo"));
        QLineEdit* editor = page->renameEditor();
        QTest::keyClick(editor, Qt::Key_Down);
        QTest::keyClick(editor, Qt::Key_F2);
        QCOMPARE(page->selectedIds(), S({"data"}));
        QCOMPARE(page->renameEditor(), editor);
        QCOMPARE(editor->text(), QStringLiteral("Fo"));
        QTest::keyClick(editor, Qt::Key_Escape);
    }

    void aSelectionMadeByDragOpensTheMenuOfSeveral() {
        // "off" is not mounted: no Pin row for this pair
        const QStringList several = S({"Abrir", "Abrir em nova janela", "-", "Mostrar mais opções"});
        QStringList seen;
        page->setMenuExecutor([&](QMenu* m, const QPoint&) { seen = texts(m); m->deleteLater(); });
        select({QStringLiteral("sys")});                     // the focus is left on a tile the drag does not select
        dragOverDataAndOff();
        QCOMPARE(page->selectedIds(), S({"data", "off"}));
        const QPoint at = tile("off").center();
        press(at, Qt::RightButton);
        QContextMenuEvent event(QContextMenuEvent::Mouse, at, page->viewport()->mapToGlobal(at));
        QApplication::sendEvent(page->viewport(), &event);
        release(at, Qt::RightButton);
        QCOMPARE(seen, several);
        QCOMPARE(page->selectedIds(), S({"data", "off"}));
        // the keyboard too: the Menu key after a drag is about what was dragged over
        select({QStringLiteral("sys")});
        dragOverDataAndOff();
        QVERIFY(page->selectedIds().contains(page->currentId()));
        seen.clear();
        QTest::keyClick(page, Qt::Key_Menu);
        QCOMPARE(seen, several);
    }

    // A click on empty ground leaves the focus rectangle on the last tile but selects nothing: no key may act on that tile.
    void keysDoNotActOnADriveThatOnlyHasTheFocusRectangle() {
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        QStringList menus;
        page->setMenuExecutor([&](QMenu* m, const QPoint&) { menus = texts(m); m->deleteLater(); });
        QApplication::clipboard()->clear();
        select({QStringLiteral("data")});
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, blank());
        QCOMPARE(page->selectedCount(), 0);
        QCOMPARE(page->currentId(), QStringLiteral("data"));
        QTest::keyClick(page, Qt::Key_F2);
        QVERIFY2(!page->renameEditor(), "F2 renames a drive that is not selected");
        QTest::keyClick(page, Qt::Key_Return);
        QVERIFY2(opened.isEmpty() && source->opened.isEmpty(), "Enter opens a drive that is not selected");
        QTest::keyClick(page, Qt::Key_Return, Qt::AltModifier);
        QVERIFY2(properties_.isEmpty(), "Alt+Enter shows the properties of a drive that is not selected");
        QTest::keyClick(page, Qt::Key_C, Qt::ControlModifier);
        QVERIFY2(!QApplication::clipboard()->mimeData() || !QApplication::clipboard()->mimeData()->hasUrls(), "Ctrl+C copies an unselected drive");
        for(const bool shiftF10 : {false, true}) {
            menus.clear();
            QTest::keyClick(page, shiftF10 ? Qt::Key_F10 : Qt::Key_Menu, shiftF10 ? Qt::ShiftModifier : Qt::NoModifier);
            QVERIFY2(!menus.isEmpty() && !menus.contains(QStringLiteral("Abrir")), "the Menu key shows the menu of an unselected drive");
        }
        QCOMPARE(page->selectedCount(), 0);
    }

    // F2 needs exactly one selected drive, the one with the focus.
    void f2NeedsExactlyTheSelectedDrive() {
        select({QStringLiteral("off"), QStringLiteral("data")});
        QCOMPARE(page->selectedCount(), 2);
        QTest::keyClick(page, Qt::Key_F2);
        QVERIFY2(!page->renameEditor(), "F2 renames one of several selected drives");
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::ControlModifier, tile("data").center());   // deselected, keeps the focus
        QCOMPARE(page->selectedIds(), S({"off"}));
        QCOMPARE(page->currentId(), QStringLiteral("data"));
        QTest::keyClick(page, Qt::Key_F2);
        QVERIFY2(!page->renameEditor(), "F2 renames the focused drive while another one is selected");
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        QTest::keyClick(page, Qt::Key_Return);
        QVERIFY(opened.isEmpty() && source->opened.isEmpty());
    }

    void theRenameEditorSitsOnTheNameAndReads_data() {
        QTest::addColumn<QByteArray>("mode");
        QTest::addColumn<bool>("dark");
        for(const char* mode : {"xl", "l", "m", "s", "list", "details", "tiles", "content"})
            for(const bool dark : {false, true}) QTest::addRow("%s %s", mode, dark ? "dark" : "light") << QByteArray(mode) << dark;
    }
    void theRenameEditorSitsOnTheNameAndReads() {
        QFETCH(QByteArray, mode);
        QFETCH(bool, dark);
        for(ExplorerDriveEntry& e : source->list) if(e.id == QLatin1String("data")) e.label.clear();   // as the real source lists a disk
        source->refresh();
        page->setStyleSheet(explorerStyleSheet(dark));   // the sheet the window puts on everything inside it
        page->setDark(dark);
        QVERIFY(page->setModeId(mode));
        page->setCurrentId(QStringLiteral("data"));
        QTest::qWait(60);
        // the page alone, without its child widgets (the editor)
        const auto painted = [this] {
            QImage image(page->viewport()->size(), QImage::Format_RGB32);
            page->viewport()->render(&image, QPoint(), QRegion(), QWidget::DrawWindowBackground);
            return image;
        };
        const QImage before = painted();
        QVERIFY(page->startRename(QStringLiteral("data")));
        QTest::qWait(30);
        const QImage during = painted();
        QLineEdit* editor = page->renameEditor();
        QVERIFY(editor);
        const QRect at = editor->geometry();
        const QRect cell = tile("data");
        QRect name;   // what stopped being painted: the old name
        for(int y = cell.top(); y <= cell.bottom(); ++y)
            for(int x = qMax(0, cell.left()); x <= qMin(cell.right(), before.width() - 1); ++x)
                if(before.pixel(x, y) != during.pixel(x, y)) name |= QRect(x, y, 1, 1);
        if(const QString shots = qEnvironmentVariable("RENAME_SHOTS"); !shots.isEmpty())
            page->grab(QRect(page->viewport()->mapTo(page, cell.topLeft()) - QPoint(30, 20), cell.size().boundedTo(QSize(420, 340)) + QSize(60, 40)))
                .save(shots + QLatin1Char('/') + QString::fromLatin1(mode) + (dark ? QStringLiteral("-dark.png") : QStringLiteral("-light.png")));
        QVERIFY2(!name.isEmpty(), "the old name is still painted behind the editor");
        const auto where = [&] {
            return QStringLiteral("editor %1,%2 %3x%4, name %5,%6 %7x%8").arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height())
                       .arg(name.x()).arg(name.y()).arg(name.width()).arg(name.height()).toUtf8();
        };
        QVERIFY2(at.top() <= name.top() && name.top() - at.top() <= 8 && at.bottom() >= name.top() + 9, where().constData());
        QVERIFY2(at.left() <= name.left() + 1 && at.right() >= qMin(name.right(), name.left() + 40), where().constData());
        QVERIFY2(at.height() <= 24, where().constData());
        const QRect bar = page->barRect(QStringLiteral("data"));
        QVERIFY2(bar.isEmpty() || !at.intersects(bar), "the editor covers the usage bar");
        QVERIFY(editor->hasSelectedText());
        const double ratio = selectionContrast(editor);
        QVERIFY2(ratio >= 4.0, qPrintable(QStringLiteral("selected text contrast %1:1").arg(ratio)));
        QTest::keyClick(editor, Qt::Key_Escape);
        QCOMPARE(painted().copy(cell), before.copy(cell));   // the name is back
    }

    // Every other line edit of a window (the rename editors of the file views among them) takes the application's sheet.
    void selectedTextReadsInEveryLineEdit_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void selectedTextReadsInEveryLineEdit() {
        QFETCH(bool, dark);
        QWidget window;
        window.setStyleSheet(explorerStyleSheet(dark));
        QLineEdit edit(QStringLiteral("Relatorio"), &window);
        edit.setGeometry(10, 10, 200, 30);
        window.resize(240, 60);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        edit.setFocus();
        edit.selectAll();
        const double ratio = selectionContrast(&edit);
        QVERIFY2(ratio >= 4.0, qPrintable(QStringLiteral("selected text contrast %1:1").arg(ratio)));
    }

    // The name is applied to the volume that was being renamed, never to whatever holds its device name by then.
    void renameChecksTheVolumeIsStillTheSameOne_data() {
        QTest::addColumn<bool>("udevKnows");
        QTest::newRow("swapped: udev says so") << true;
        QTest::newRow("swapped: only UDisks says so") << false;
    }
    void renameChecksTheVolumeIsStillTheSameOne() {
        if(!haveBus()) QSKIP("no private session bus (run under dbus-run-session)");
        QFETCH(bool, udevKnows);
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        select({QStringLiteral("data")});
        typeNewLabel("data", QStringLiteral("Fotos"));
        if(udevKnows) swapDisk(QStringLiteral("another"));
        else udisks_.uuid = QStringLiteral("another");
        QTest::keyClick(page->renameEditor(), Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(errors.size(), 1, 3000);
        QCOMPARE(setLabelCalls(), QStringList());
        // the pane asks with the facts it read when its box opened: the same check
        swapDisk(QStringLiteral("uuid-sdb1"));
        const ExplorerVolume::Facts facts = ExplorerVolume::probe(QStringLiteral("/dev/sdb1"), QStringLiteral("/tmp/p17m/data"));
        swapDisk(QStringLiteral("another"));
        udisks_.uuid = QStringLiteral("another");
        QString said;
        bool done = false;
        ExplorerVolume::rename(facts, QStringLiteral("Fotos"), this, [&](bool ok, const QString& error) { done = true; said = ok ? QString() : error; });
        QTRY_VERIFY(done);
        QVERIFY(!said.isEmpty());
        QCOMPARE(setLabelCalls(), QStringList());
    }
    void formatChecksTheVolumeIsStillTheSameOne() {
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        const auto opened = menu("data", false);   // the menu is up while the disk is swapped
        swapDisk(QStringLiteral("another"));
        row(opened.get(), "explorerComputerFormat")->trigger();
        QTest::qWait(300);
        QVERIFY2(!QFile::exists(toolLog()), "the disk tool was opened on another volume");
        QCOMPARE(errors.size(), 1);
    }

    // Leaving the editor by changing tabs confirms the name; closing the tab does the same, and so does leaving the page in the tab.
    void leavingTheEditorConfirmsTheName_data() {
        QTest::addColumn<QString>("how");
        for(const char* how : {"switch tab", "close tab", "go elsewhere"}) QTest::newRow(how) << QString::fromLatin1(how);
    }
    void leavingTheEditorConfirmsTheName() {
        if(!haveBus()) QSKIP("no private session bus (run under dbus-run-session)");
        QFETCH(QString, how);
        explorerSetComputerSourceFactory([](QObject* parent) {
            auto* s = new FakeSource(parent);
            s->list = fixture();
            return s;
        });
        const auto restore = qScopeGuard([] { explorerSetComputerSourceFactory({}); });
        std::unique_ptr<MainWindow> w(new MainWindow(Fm::FilePath::fromUri("computer:///")));
        w->resize(1100, 700);
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        w->activateWindow();
        w->addTab(Fm::FilePath::fromLocalPath(QFile::encodeName(dir_.path()).constData()));
        auto* tabs = w->findChild<QTabWidget*>();
        Q_UNUSED(tabs);
        QTabBar* bar = nullptr;
        for(QTabBar* b : w->findChildren<QTabBar*>()) if(b->inherits("PCManFM::TabBar")) bar = b;
        QVERIFY(bar && bar->count() == 2);
        bar->setCurrentIndex(0);
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        QPointer<ExplorerComputerPage> computer = w->currentPage()->computerPage();
        QTRY_VERIFY(computer->isVisible() && computer->itemCount() > 1);
        QVERIFY(computer->startRename(QStringLiteral("data")));
        QTest::keyClicks(computer->renameEditor(), QStringLiteral("Fotos"));
        if(how == QLatin1String("switch tab")) bar->setCurrentIndex(1);
        else if(how == QLatin1String("close tab")) w->findChild<QAction*>(QStringLiteral("actionCloseTab"))->trigger();
        else w->chdir(Fm::FilePath::fromLocalPath(QFile::encodeName(dir_.path()).constData()));
        QTRY_COMPARE_WITH_TIMEOUT(setLabelCalls(), QStringList{QStringLiteral("SetLabel /org/freedesktop/UDisks2/block_devices/sdb1 Fotos")}, 3000);
    }

    void theSystemDiskAndFstabVolumesCannotBeRenamed() {
        for(const char* id : {"sys", "tab", "usb", "cd", "net"}) QVERIFY2(!page->startRename(QString::fromLatin1(id)), id);
        select({QStringLiteral("sys")});
        QTest::keyClick(page, Qt::Key_F2);
        QVERIFY(!page->renameEditor());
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
    app.settings().load(QStringLiteral("volumemenu-test"));
    app.setQuitOnLastWindowClosed(false);
    VolumeMenuTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_volumemenu.moc"
