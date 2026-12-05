// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// explorerqt-portal: xdg-desktop-portal FileChooser backend of ExplorerQt + the command line of its opt-in.
//
//   explorerqt-portal [--backend]       the D-Bus service (what the .service file runs)
//   explorerqt-portal --status [--json]
//   explorerqt-portal --enable | --disable | --forget [--json]
//   explorerqt-portal --help | --version
//
// Every message is ENGLISH (the default language of the app): this program loads no catalogue. The sentences of the opt-in come from
// OptIn::codeTextEnglish().
// docs/fidelity/file-dialog-portal.md
#include "portalservice.h"

#include "../pcmanfm/explorerportaloptin.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace OptIn = ExplorerPortalOptIn;

namespace {

const char* modeName(OptIn::Mode m)
{
    switch(m) {
    case OptIn::Mode::Disabled: return "disabled";
    case OptIn::Mode::Enabled: return "enabled";
    case OptIn::Mode::ModifiedByOthers: return "modified-by-others";
    case OptIn::Mode::Stale: return "stale";
    }
    return "?";
}

const char* outcomeName(OptIn::Outcome o)
{
    switch(o) {
    case OptIn::Outcome::Done: return "done";
    case OptIn::Outcome::NoChange: return "no-change";
    case OptIn::Outcome::Refused: return "refused";
    case OptIn::Outcome::Error: return "error";
    }
    return "?";
}

void usage(QTextStream& out)
{
    out << "usage: explorerqt-portal [--backend]\n"
           "       explorerqt-portal --status [--json]\n"
           "       explorerqt-portal --enable | --disable | --forget [--json]\n"
           "\n"
           "  --backend   run the D-Bus backend of the file dialog (what the .service does; the default with no arguments)\n"
           "  --status    show whether the option is on, which system files exist and which file would be edited\n"
           "  --enable    turn on: writes only ~/.config/xdg-desktop-portal/[<desktop>-]portals.conf (backing up what was there)\n"
           "  --disable   turn off: gives the file back as it was (refuses if someone changed it after us)\n"
           "  --forget    delete only ExplorerQt's record, without touching portals.conf\n"
           "  --json      output for scripts\n"
           "Nothing is restarted: after --enable/--disable, log out and back in or run  "
        << OptIn::kRestartCommand << "\n";
}

int runOptIn(const QString& action, bool json)
{
    QTextStream out(stdout);
    const OptIn::Dirs dirs = OptIn::Dirs::fromEnvironment();
    if(action == QLatin1String("--status")) {
        const OptIn::Status s = OptIn::status(dirs);
        if(json) {
            QJsonObject o;
            o.insert(QStringLiteral("mode"), QString::fromLatin1(modeName(s.mode)));
            o.insert(QStringLiteral("target"), s.targetConf);
            o.insert(QStringLiteral("effective"), s.effectiveConf);
            o.insert(QStringLiteral("recordedTarget"), s.recordedTarget);
            o.insert(QStringLiteral("baseSourceChanged"), s.baseSourceChanged);
            o.insert(QStringLiteral("problem"), s.problem);
            o.insert(QStringLiteral("profile"), s.profile);
            o.insert(QStringLiteral("searchOrder"), QJsonArray::fromStringList(OptIn::searchOrder(dirs)));
            QJsonObject h;
            h.insert(QStringLiteral("ok"), s.health.ok());
            h.insert(QStringLiteral("portalFile"), s.health.portalFile);
            h.insert(QStringLiteral("serviceFile"), s.health.serviceFile);
            h.insert(QStringLiteral("backendExecutable"), s.health.backendExecutable);
            h.insert(QStringLiteral("portalPath"), s.health.portalPath);
            h.insert(QStringLiteral("servicePath"), s.health.servicePath);
            h.insert(QStringLiteral("backendPath"), s.health.backendPath);
            o.insert(QStringLiteral("health"), h);
            out << QJsonDocument(o).toJson(QJsonDocument::Compact) << "\n";
            return 0;
        }
        out << "state: " << modeName(s.mode) << "\n";
        out << "system files: " << (s.health.ok() ? "ok" : "INCOMPLETE") << "  (.portal " << (s.health.portalFile ? "yes" : "NO")
            << ", .service " << (s.health.serviceFile ? "yes" : "NO") << ", executable " << (s.health.backendExecutable ? "yes" : "NO") << ")\n";
        out << "file the portal uses today: " << (s.effectiveConf.isEmpty() ? QStringLiteral("(none)") : s.effectiveConf) << "\n";
        out << "file that would be edited: " << s.targetConf << "\n";
        if(s.mode == OptIn::Mode::Enabled && !s.health.ok()) {
            out << "WARNING: enabled, but the system files are incomplete: turn it off with --disable.\n";
        }
        if(s.baseSourceChanged) {
            out << "note: the system file the configuration was copied from has changed since (turn it off and on again to copy it again).\n";
        }
        if(!s.problem.isEmpty()) {
            out << "problem: " << OptIn::codeTextEnglish(s.problem) << "\n";
        }
        return 0;
    }
    OptIn::Result r;
    if(action == QLatin1String("--enable")) {
        r = OptIn::enable(dirs);
    } else if(action == QLatin1String("--disable")) {
        r = OptIn::disable(dirs);
    } else {
        r = OptIn::forget(dirs);
    }
    if(json) {
        QJsonObject o;
        o.insert(QStringLiteral("outcome"), QString::fromLatin1(outcomeName(r.outcome)));
        o.insert(QStringLiteral("code"), r.code);
        o.insert(QStringLiteral("detail"), r.detail);
        o.insert(QStringLiteral("path"), r.path);
        o.insert(QStringLiteral("restartNeeded"), r.restartNeeded);
        out << QJsonDocument(o).toJson(QJsonDocument::Compact) << "\n";
    } else {
        out << OptIn::codeTextEnglish(r.code) << "\n";
        if(!r.detail.isEmpty() && r.outcome != OptIn::Outcome::Done) {
            out << "  " << r.detail << "\n";
        }
        if(r.restartNeeded) {
            out << "For this to take effect the portal must restart (it only reads the configuration at start-up): log out and back in, or run\n"
                << "  " << OptIn::kRestartCommand << "\n"
                << "(a file dialog open at that moment will be closed). Nothing was restarted by this program.\n";
        }
    }
    return r.outcome == OptIn::Outcome::Done || r.outcome == OptIn::Outcome::NoChange ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("explorerqt-portal"));
    const QStringList args = app.arguments().mid(1);
    QTextStream err(stderr);
    QString action = QStringLiteral("--backend");
    bool json = false;
    for(const QString& a : args) {
        if(a == QLatin1String("--json")) {
            json = true;
        } else if(a == QLatin1String("--help") || a == QLatin1String("-h")) {
            QTextStream out(stdout);
            usage(out);
            return 0;
        } else if(a == QLatin1String("--version")) {
            QTextStream(stdout) << "explorerqt-portal " << EXPLORERQT_VERSION << "\n";
            return 0;
        } else if(a == QLatin1String("--backend") || a == QLatin1String("--status") || a == QLatin1String("--enable") ||
                  a == QLatin1String("--disable") || a == QLatin1String("--forget")) {
            action = a;
        } else {
            err << "explorerqt-portal: unknown argument: " << a << "\n";
            usage(err);
            return 2;
        }
    }
    if(action != QLatin1String("--backend")) {
        return runOptIn(action, json);
    }
    if(json) {
        err << "explorerqt-portal: --json does not apply to the backend\n";
        return 2;
    }
    PortalService service;
    if(!service.start()) {
        return 1;
    }
    return app.exec();
}
