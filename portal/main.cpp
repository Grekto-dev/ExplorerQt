// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// explorerqt-portal: xdg-desktop-portal FileChooser backend of ExplorerQt + the command line of its opt-in.
//
//   explorerqt-portal [--backend]       the D-Bus service (what the .service file runs)
//   explorerqt-portal --status [--json]
//   explorerqt-portal --enable | --disable | --forget [--json]
//   explorerqt-portal --help | --version
//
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
    out << "uso: explorerqt-portal [--backend]\n"
           "     explorerqt-portal --status [--json]\n"
           "     explorerqt-portal --enable | --disable | --forget [--json]\n"
           "\n"
           "  --backend   executa o backend D-Bus do seletor de arquivos (é o que o .service faz; padrão sem argumentos)\n"
           "  --status    mostra se a opção está ligada, quais arquivos de sistema existem e qual arquivo seria editado\n"
           "  --enable    liga: grava só ~/.config/xdg-desktop-portal/[<desktop>-]portals.conf (com cópia de segurança do que já existia)\n"
           "  --disable   desliga: devolve o arquivo ao que era (recusa se alguém o alterou depois de nós)\n"
           "  --forget    apaga só o registro do ExplorerQt, sem tocar no portals.conf\n"
           "  --json      saída para scripts\n"
           "Nada é reiniciado: depois de --enable/--disable encerre a sessão ou rode  "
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
        out << "estado: " << modeName(s.mode) << "\n";
        out << "arquivos de sistema: " << (s.health.ok() ? "ok" : "INCOMPLETOS") << "  (.portal " << (s.health.portalFile ? "sim" : "NÃO")
            << ", .service " << (s.health.serviceFile ? "sim" : "NÃO") << ", executável " << (s.health.backendExecutable ? "sim" : "NÃO") << ")\n";
        out << "arquivo que o portal usa hoje: " << (s.effectiveConf.isEmpty() ? QStringLiteral("(nenhum)") : s.effectiveConf) << "\n";
        out << "arquivo que seria editado: " << s.targetConf << "\n";
        if(s.mode == OptIn::Mode::Enabled && !s.health.ok()) {
            out << "ATENÇÃO: ligado, mas os arquivos de sistema estão incompletos: desligue com --disable.\n";
        }
        if(s.baseSourceChanged) {
            out << "aviso: o arquivo do sistema de onde copiamos a configuração mudou desde então (desligue e ligue de novo para recopiar).\n";
        }
        if(!s.problem.isEmpty()) {
            out << "problema: " << OptIn::codeText(s.problem) << "\n";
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
        out << OptIn::codeText(r.code) << "\n";
        if(!r.detail.isEmpty() && r.outcome != OptIn::Outcome::Done) {
            out << "  " << r.detail << "\n";
        }
        if(r.restartNeeded) {
            out << "Para valer, o portal precisa reiniciar (ele só lê a configuração ao iniciar): encerre e inicie a sessão, ou rode\n"
                << "  " << OptIn::kRestartCommand << "\n"
                << "(um diálogo de arquivo aberto naquele instante será fechado). Nada foi reiniciado por este programa.\n";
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
            err << "explorerqt-portal: argumento desconhecido: " << a << "\n";
            usage(err);
            return 2;
        }
    }
    if(action != QLatin1String("--backend")) {
        return runOptIn(action, json);
    }
    if(json) {
        err << "explorerqt-portal: --json não se aplica ao backend\n";
        return 2;
    }
    PortalService service;
    if(!service.start()) {
        return 1;
    }
    return app.exec();
}
