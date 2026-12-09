// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermenuengine.h"
#include "application.h"
#include "explorermenustore.h"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <memory>

namespace PCManFM {
namespace ExplorerMenuEngine {
namespace EMC = ExplorerMenuConfig;
namespace {

constexpr qsizetype kOutputTailBytes = 16 * 1024;   // what is kept of the output of a command that is waited for

QString tr(const char* s) { return QCoreApplication::translate("PCManFM::ExplorerMenuEngine", s); }

std::function<QString()>& terminalProvider() { static std::function<QString()> f; return f; }
std::function<void(const QString&, const QString&)>& errorSink() { static std::function<void(const QString&, const QString&)> f; return f; }

void report(QWidget* parent, const QString& title, const QString& message) {
    if(errorSink()) { errorSink()(title, message); return; }
    if(!parent) parent = QApplication::activeWindow();
    auto* box = new QMessageBox(QMessageBox::Warning, title, message, QMessageBox::Ok, parent);
    box->setObjectName(QStringLiteral("explorerMenuCommandError"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);   // never blocks the file manager
    box->show();
}

QAction* makeCustomAction(QMenu* menu, const EMC::Entry& e, const EMC::Context& ctx) {
    auto* a = new QAction(e.label, menu);
    a->setObjectName(QStringLiteral("ctxCustom:") + e.id);
    if(!e.icon.isEmpty()) a->setIcon(QIcon::fromTheme(e.icon));
    a->setToolTip(EMC::commandLineForDisplay(e.command));
    QPointer<QWidget> parent(menu->parentWidget());
    // Everything the command needs is copied now; the click only starts the process.
    QObject::connect(a, &QAction::triggered, a, [command = e.command, ctx, label = e.label, parent] { run(command, ctx, label, parent); });
    return a;
}

void fillCustom(QMenu* menu, const QList<EMC::PlanNode>& nodes, const EMC::Context& ctx, const Options& options) {
    for(const auto& n : nodes) {
        switch(n.type) {
        case EMC::PlanNode::Type::Separator: menu->addSeparator(); break;
        case EMC::PlanNode::Type::Custom: menu->addAction(makeCustomAction(menu, n.entry, ctx)); break;
        case EMC::PlanNode::Type::Submenu: {
            auto* sub = new QMenu(n.entry.label, menu);
            sub->setObjectName(QStringLiteral("ctxCustomMenu:") + n.entry.id);
            if(!n.entry.icon.isEmpty()) sub->setIcon(QIcon::fromTheme(n.entry.icon));
            fillCustom(sub, n.children, ctx, options);
            if(options.styleSubmenu) options.styleSubmenu(sub);
            menu->addMenu(sub);
            break;
        }
        default: break;   // built-in nodes never occur inside custom submenus
        }
    }
}

// A program name -> the absolute path that is started. The process changes to the working directory (by default the shown folder) before it
// executes, so nothing may be left to a lookup relative to it: a name without '/' is searched in the ABSOLUTE entries of PATH only (an
// entry like "." or an empty one would name the shown folder, where a file can be planted), and a path with '/' must already be absolute.
bool resolveProgram(const QString& name, QString* out, QString* error) {
    QString program = name;
    if(!program.contains(QLatin1Char('/'))) {
        program.clear();
        const QStringList dirs = QString::fromLocal8Bit(qgetenv("PATH")).split(QLatin1Char(':'));
        for(const QString& dir : dirs) {
            if(!dir.startsWith(QLatin1Char('/'))) continue;   // relative or empty entry: skipped, never resolved against any directory
            const QFileInfo fi(QDir(dir).filePath(name));
            if(fi.isFile() && fi.isExecutable()) { program = fi.absoluteFilePath(); break; }
        }
        if(program.isEmpty()) { *error = tr("Programa «%1» não encontrado no PATH (entradas relativas, como «.» ou vazia, são ignoradas).").arg(name); return false; }
    } else if(!program.startsWith(QLatin1Char('/'))) {
        *error = tr("O programa «%1» não é um caminho absoluto; um caminho relativo dependeria da pasta de trabalho.").arg(program);
        return false;
    }
    const QFileInfo fi(program);
    if(!fi.exists() || fi.isDir() || !fi.isExecutable()) { *error = tr("«%1» não existe ou não é executável.").arg(program); return false; }
    *out = program;
    return true;
}

}  // namespace

QString configuredTerminalCommand() {
    if(terminalProvider()) return terminalProvider()();
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) return app->settings().terminal();
    return {};
}
void setTerminalCommandProvider(std::function<QString()> provider) { terminalProvider() = std::move(provider); }
void setErrorSink(std::function<void(const QString&, const QString&)> sink) { errorSink() = std::move(sink); }

QStringList apply(QMenu* menu, const EMC::Context& ctx, const Builtins& builtins, const Options& options) {
    return apply(menu, ExplorerMenuStore::current(), ctx, builtins, options);
}

QStringList apply(QMenu* menu, const EMC::Config& config, const EMC::Context& ctx, const Builtins& builtins, const Options& options) {
    QStringList notes;
    if(!menu) return notes;
    QHash<QAction*, QString> idOf;
    for(auto it = builtins.actions.begin(); it != builtins.actions.end(); ++it) if(it.value()) idOf.insert(it.value(), it.key());

    // 1. the arrangement the menu has now
    const QList<QAction*> old = menu->actions();
    QStringList base;
    QList<QAction*> extras, hidden;
    for(QAction* a : old) {
        if(a->isSeparator()) { base << QString::fromLatin1(EMC::kSeparatorMarker); continue; }
        if(idOf.contains(a)) {
            if(!a->isVisible()) { hidden << a; continue; }
            base << idOf.value(a);
        } else if(a->isVisible()) {
            extras << a;
            if(!base.contains(QString::fromLatin1(EMC::kExtrasId))) base << QString::fromLatin1(EMC::kExtrasId);
        } else hidden << a;
    }
    // Extras that were not adjacent: they all go to the first extras slot (the catalogue has one "Outros itens do sistema").

    // 2. the plan
    const QList<EMC::PlanNode> nodes = EMC::plan(config, ctx, base, &notes);
    bool onlyBase = true;
    QStringList planned;
    for(const auto& n : nodes) {
        if(n.type == EMC::PlanNode::Type::Custom || n.type == EMC::PlanNode::Type::Submenu) onlyBase = false;
        planned << (n.type == EMC::PlanNode::Type::Separator ? QString::fromLatin1(EMC::kSeparatorMarker) : n.id);
    }
    if(onlyBase && planned == base) return notes;   // nothing to change: the menu stays exactly as it was built

    // 3. rebuild: the same QAction objects, new order
    for(QAction* a : old) menu->removeAction(a);
    QSet<QAction*> placed;
    for(const auto& n : nodes) {
        switch(n.type) {
        case EMC::PlanNode::Type::Separator: menu->addSeparator(); break;
        case EMC::PlanNode::Type::Builtin: {
            QAction* a = builtins.actions.value(n.id);
            if(a && !placed.contains(a)) { menu->addAction(a); placed.insert(a); }
            break;
        }
        case EMC::PlanNode::Type::Extras:
            for(QAction* a : std::as_const(extras)) if(!placed.contains(a)) { menu->addAction(a); placed.insert(a); }
            break;
        case EMC::PlanNode::Type::Custom:
        case EMC::PlanNode::Type::Submenu: {
            fillCustom(menu, QList<EMC::PlanNode>{n}, ctx, options);
            break;
        }
        }
    }
    // 4. safety net: a standard action that the plan did not place (or a hidden one) is put back, never dropped
    for(QAction* a : old) {
        if(a->isSeparator() || placed.contains(a)) continue;
        menu->addAction(a);
        placed.insert(a);
        if(a->isVisible()) notes << tr("A entrada padrão «%1» não estava no plano e foi recolocada no fim.").arg(a->text());
    }
    for(QAction* a : old) if(a->isSeparator()) a->deleteLater();
    return notes;
}

void run(const EMC::Command& command, const EMC::Context& ctx, const QString& label, QWidget* parent) {
    const QString title = tr("Menu de contexto: %1").arg(label);
    EMC::Invocation inv = EMC::buildInvocation(command, ctx);
    QString problem;
    if(inv.error.isEmpty() && command.inTerminal) {
        // The user's program travels INSIDE the terminal's fixed script (sh -c '"$0" "$@"'), where the shell would look it up in PATH with the
        // shown folder as the working directory: a script planted there would run. It is resolved to an absolute path HERE, before it is wrapped.
        QString absolute;
        if(!resolveProgram(inv.program, &absolute, &problem)) { report(parent, title, problem); return; }
        inv.program = absolute;
        inv = EMC::wrapInTerminal(inv, configuredTerminalCommand());
    }
    if(!inv.error.isEmpty()) { report(parent, title, inv.error); return; }
    // The program is resolved NOW to an absolute path, and that is what is started: the process changes to the working directory (by default the
    // shown folder) before it executes, so a relative name there would run whatever file sits in that folder.
    QString program;
    if(!resolveProgram(inv.program, &program, &problem)) { report(parent, title, problem); return; }
    if(!inv.workDir.isEmpty() && !QDir(inv.workDir).exists()) { report(parent, title, tr("A pasta de trabalho «%1» não existe.").arg(inv.workDir)); return; }
    if(inv.wait) {
        auto* p = new QProcess(qApp);
        p->setProgram(program);
        p->setArguments(inv.args);
        if(!inv.workDir.isEmpty()) p->setWorkingDirectory(inv.workDir);
        p->setProcessChannelMode(QProcess::MergedChannels);
        p->setStandardInputFile(QProcess::nullDevice());   // the command sees end-of-file at once instead of waiting for input nobody will type
        // Only the TAIL of the output is kept (what an error message shows): a command that writes without end cannot grow the application.
        auto tail = std::make_shared<QByteArray>();
        QObject::connect(p, &QProcess::readyRead, p, [p, tail] {
            tail->append(p->readAll());
            if(tail->size() > kOutputTailBytes) tail->remove(0, tail->size() - kOutputTailBytes);
        });
        QPointer<QWidget> guard(parent);
        QObject::connect(p, &QProcess::errorOccurred, p, [p, title, guard](QProcess::ProcessError e) {
            if(e == QProcess::FailedToStart) { report(guard, title, tr("Não foi possível iniciar: %1").arg(p->errorString())); p->deleteLater(); }
        });
        QObject::connect(p, &QProcess::finished, p, [p, title, guard, tail](int code, QProcess::ExitStatus status) {
            tail->append(p->readAll());
            if(tail->size() > kOutputTailBytes) tail->remove(0, tail->size() - kOutputTailBytes);
            if(status != QProcess::NormalExit || code != 0) {
                QString out = QString::fromUtf8(*tail).trimmed();
                if(out.size() > 1500) out = QStringLiteral("…") + out.right(1500);
                report(guard, title, (status == QProcess::NormalExit ? tr("O comando terminou com código %1.").arg(code) : tr("O comando foi interrompido.")) + (out.isEmpty() ? QString() : QStringLiteral("\n\n") + out));
            }
            p->deleteLater();
        });
        p->start();
        return;
    }
    QProcess proc;
    proc.setProgram(program);
    proc.setArguments(inv.args);
    if(!inv.workDir.isEmpty()) proc.setWorkingDirectory(inv.workDir);
    proc.setStandardInputFile(QProcess::nullDevice());   // like a waited command: never the application's own input (a terminal or a pipe)
    qint64 pid = 0;
    if(!proc.startDetached(&pid)) report(parent, title, tr("Não foi possível iniciar: %1").arg(proc.errorString()));
}

}  // namespace ExplorerMenuEngine
}  // namespace PCManFM
