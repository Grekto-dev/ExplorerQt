// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Evidence helper (not a test): the real MainWindow on computer:/// with SIMULATED volumes (the Windows reference machine),
// for the private-Xephyr captures of docs/fidelity/this-computer-page.md. Never touches the host volumes.
#include "application.h"
#include "mainwindow.h"
#include "explorercomputerpage.h"
#include "tabpage.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QApplication>
#include <QTemporaryDir>
#include <QTimer>

using namespace PCManFM;

namespace {
class FixtureSource : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QStringLiteral("simulado")); }
    void eject(const QString&) override {}
};
}

int main(int argc, char** argv) {
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    app.settings().load(QStringLiteral("computer-shot"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    const QByteArray set = qgetenv("COMPUTER_SHOT_SET");   // "windows" (default) or "linux" (the user's machine of the screenshot)
    explorerSetComputerSourceFactory([set](QObject* parent) {
        auto* s = new FixtureSource(parent);
        const double G = 1024.0 * 1024 * 1024;
        const auto mk = [&](const char* id, const char* name, ExplorerDriveEntry::Kind k, double total, double used, bool sys = false) {
            ExplorerDriveEntry e; e.id = QString::fromLatin1(id); e.name = QString::fromUtf8(name); e.kind = k; e.system = sys; e.mounted = true;
            e.uri = QStringLiteral("file:///"); e.fsType = QStringLiteral("NTFS"); e.total = qint64(total * G); e.free = qint64(e.total * (1 - used)); return e;
        };
        if(set == "linux") {
            s->list << mk("root", "Sistema de arquivos", ExplorerDriveEntry::Fixed, 233.0, 0.48, true)
                    << mk("k", "KINGSTON", ExplorerDriveEntry::Removable, 28.9, 0.32)
                    << mk("s", "SAMSUNG", ExplorerDriveEntry::Removable, 931.5, 0.71)
                    << mk("w", "Windows (C:)", ExplorerDriveEntry::Fixed, 62.85, 0.9)
                    << mk("n1", "compartilhado-pedro", ExplorerDriveEntry::Network, 0, 0)
                    << mk("n2", "Data em host.lan", ExplorerDriveEntry::Network, 500.0, 0.6);
            s->list[4].total = -1; s->list[4].free = -1;
        } else {
            auto c = mk("c", "Windows (C:)", ExplorerDriveEntry::Fixed, 62.85, 0.836, true);
            ExplorerDriveEntry cd; cd.id = QStringLiteral("d"); cd.name = QStringLiteral("Unidade de CD (D:)"); cd.label = QStringLiteral("virtio-win-0.1.302");
            cd.kind = ExplorerDriveEntry::Optical; cd.mounted = true; cd.uri = QStringLiteral("file:///"); cd.total = 836LL * 1024 * 1024; cd.free = 0; cd.canEject = true; cd.fsType = QStringLiteral("CDFS");
            ExplorerDriveEntry z; z.id = QStringLiteral("z"); z.name = QStringLiteral("Data (\\\\host.lan) (Z:)"); z.kind = ExplorerDriveEntry::Network; z.connected = false;
            s->list << c << cd << z;
        }
        return static_cast<ExplorerComputerSource*>(s);
    });
    for(QWidget* top : QApplication::topLevelWidgets()) top->close();   // the window the application opened on cwd
    auto* w = new MainWindow(Fm::FilePath::fromUri("computer:///"));
    w->resize(1262 + 168, 800);
    w->show();
    const QByteArray mode = qgetenv("COMPUTER_SHOT_MODE");
    if(!mode.isEmpty()) QTimer::singleShot(1200, w, [w, mode] { if(auto* p = w->currentPage()) if(p->computerPage()) p->computerPage()->setModeId(mode); });
    QTimer::singleShot(1000, w, [w] { for(QWidget* top : QApplication::topLevelWidgets()) if(top != w && qobject_cast<MainWindow*>(top)) top->close(); w->raise(); });
    return app.exec();
}
