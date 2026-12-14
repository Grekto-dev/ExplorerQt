// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdefaultfmbox.h"

#include "application.h"
#include "explorerfilemanager1.h"

#include <QDBusConnection>

#include "explorerappicons.h"
#include "explorermessagebox.h"
#include "explorersafetext.h"

#include <QCoreApplication>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>
#include <memory>

namespace PCManFM {

namespace {

std::unique_ptr<ExplorerDefaultFm::Environment> g_environment;

QLabel* makeLabel(const QString& text, QWidget* parent, const char* objectName, bool ltr = false) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QString::fromLatin1(objectName));
    label->setTextFormat(Qt::PlainText);   // names of applications and paths are text, never markup
    label->setWordWrap(true);
    if(ltr) {
        label->setLayoutDirection(Qt::LeftToRight);
        label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    }
    return label;
}

QString safe(const QString& text) { return explorerSafeText(text); }

}  // namespace

void ExplorerDefaultFmBox::setEnvironmentForTesting(const ExplorerDefaultFm::Environment* environment) {
    g_environment.reset(environment ? new ExplorerDefaultFm::Environment(*environment) : nullptr);
}

ExplorerDefaultFm::Environment ExplorerDefaultFmBox::currentEnvironment() {
    if(g_environment) return *g_environment;
    return ExplorerDefaultFm::Environment::fromEnvironment();
}

ExplorerDefaultFmBox::ExplorerDefaultFmBox(QWidget* parent) : QGroupBox(tr("Gerenciador de arquivos padrão"), parent) {
    setObjectName(QStringLiteral("defaultFmGroup"));
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(makeLabel(tr("Faz do ExplorerQt o aplicativo que o sistema usa para abrir pastas. Vale só para a sua conta, é opcional e dá para reverter aqui. Nada é gravado até você clicar no botão."), this, "defaultFmIntro"));

    auto* form = new QFormLayout();
    auto* currentLabel = new QLabel(tr("Padrão agora:"), this);
    currentLabel->setObjectName(QStringLiteral("defaultFmCurrentLabel"));
    currentLabel->setWordWrap(true);
    currentValue_ = makeLabel(QString(), this, "defaultFmCurrent");
    previousLabel_ = new QLabel(tr("Antes deste botão:"), this);
    previousLabel_->setObjectName(QStringLiteral("defaultFmPreviousLabel"));
    previousLabel_->setWordWrap(true);
    previousValue_ = makeLabel(QString(), this, "defaultFmPrevious");
    form->addRow(currentLabel, currentValue_);
    form->addRow(previousLabel_, previousValue_);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(form);
    hint_ = makeLabel(QString(), this, "defaultFmHint");
    layout->addWidget(hint_);

    button_ = new QPushButton(tr("Definir como gerenciador de arquivos padrão"), this);
    button_->setObjectName(QStringLiteral("defaultFmToggle"));
    button_->setAutoDefault(false);
    auto* row = new QHBoxLayout();
    row->addWidget(button_);
    row->addStretch(1);
    layout->addLayout(row);
    result_ = makeLabel(QString(), this, "defaultFmResult");
    result_->hide();
    layout->addWidget(result_);
    connect(button_, &QPushButton::clicked, this, &ExplorerDefaultFmBox::clicked);

    // One watcher for the whole process (ExplorerAppIcons' hub): it sees mimeapps.list and the applications change and says so after its
    // coalescing window (400 ms). Nothing is polled and no inotify instance is added.
    connect(ExplorerAppIcons::notifier(), &ExplorerAppIcons::Notifier::associationsChanged, this, [this] { if(read_ && !busy_) refresh(); });
}

void ExplorerDefaultFmBox::showEvent(QShowEvent* event) {
    QGroupBox::showEvent(event);
    if(!read_) refresh();
}

void ExplorerDefaultFmBox::refresh() {
    read_ = true;
    applyStatus(ExplorerDefaultFm::status(currentEnvironment()));
}

// Who the default was before this button set it, as a sentence fragment (name read from its .desktop now).
QString ExplorerDefaultFmBox::previousText(const ExplorerDefaultFm::Status& st) {
    if(st.previous.installed) {
        const QString name = safe(st.previous.name.isEmpty() ? st.previous.id : st.previous.name);
        return st.previousExplicit ? name : tr("%1 (escolha automática do sistema)").arg(name);
    }
    if(st.previous.valid()) return tr("%1 (não está mais instalado)").arg(safe(st.previous.id));
    return tr("Nenhum (o sistema não tinha um padrão)");
}

void ExplorerDefaultFmBox::applyStatus(const ExplorerDefaultFm::Status& st) {
    using ExplorerDefaultFm::State;
    status_ = st;
    // who is the default now
    QString current;
    if(!st.current.valid()) current = tr("Nenhum aplicativo definido");
    else current = safe(st.current.name.isEmpty() ? st.current.id : st.current.name);
    currentValue_->setText(current);

    // who it was before (only when this button set it)
    const bool haveRecord = st.state == State::DefaultSetHere;
    previousLabel_->setVisible(haveRecord);
    previousValue_->setVisible(haveRecord);
    if(haveRecord) previousValue_->setText(previousText(st));
    else previousValue_->clear();

    QString hint;
    bool enabled = true;
    QString text = tr("Definir como gerenciador de arquivos padrão");
    switch(st.state) {
    case State::NotInstalled:
        enabled = false;
        hint = notInstalledHint(st);
        break;
    case State::NotDefault:
        if(st.staleRecord) hint = tr("Outro programa mudou o padrão depois que você usou este botão.");
        break;
    case State::DefaultSetHere:
        text = tr("Reverter ao gerenciador anterior");
        break;
    case State::DefaultOutside:
        text = tr("Reverter ao gerenciador anterior");
        enabled = false;
        hint = tr("O ExplorerQt já é o gerenciador de arquivos padrão, mas não foi definido por este botão: não há registro de qual era o anterior.");
        break;
    }
    button_->setText(text);
    // A script whose glyphs come from a fallback font taller than the main one (Devanagari at 150 % of the font) draws taller than the line the
    // button's size hint counts: the button is at least as tall as its own text plus the 2 x (2 padding + 1 border) of the dialog skin.
    const QFontMetricsF metrics(button_->font(), button_);
    const qreal textHeight = qMax(metrics.height(), metrics.boundingRect(QRectF(0, 0, 100000, 100000), Qt::TextSingleLine, text).height());
    button_->setMinimumHeight(qMax(button_->sizeHint().height(), int(std::ceil(textHeight)) + 6));
    button_->setEnabled(enabled && !busy_);
    button_->setToolTip(enabled ? QString() : hint);
    hint_->setText(hint);
    hint_->setVisible(!hint.isEmpty());
}

QString ExplorerDefaultFmBox::notInstalledHint(const ExplorerDefaultFm::Status& st) {
    return tr("Esta cópia do ExplorerQt não está instalada como aplicativo: o sistema não tem o atalho %1 (ou ele aponta para um programa que não existe). Instale o ExplorerQt e abra-o de lá.").arg(safe(st.self.id));
}

bool ExplorerDefaultFmBox::confirm(const QString& text, const QString& info, const QString& acceptText) {
    ExplorerMessageBox box(window());
    box.setObjectName(QStringLiteral("defaultFmConfirm"));
    box.setSeverity(ExplorerMessageBox::Severity::Question);
    box.setTitle(tr("Gerenciador de arquivos padrão"));
    box.setTextFormat(Qt::PlainText);
    box.setText(text);
    box.setInformativeText(info);
    const int yes = box.addButton(acceptText, ExplorerMessageBox::Role::Accept);
    const int no = box.addButton(QCoreApplication::translate("PCManFM::ExplorerPortalPage", "Cancelar"), ExplorerMessageBox::Role::Reject);
    box.setDefaultButton(no);    // Cancel is the default: Enter never changes the system
    box.setEscapeButton(no);
    return box.exec() == yes;
}

void ExplorerDefaultFmBox::clicked() {
    using ExplorerDefaultFm::State;
    if(busy_) return;
    busy_ = true;
    button_->setEnabled(false);
    result_->hide();
    // read again right now: the confirmation must be about the state of the system, not of a minute ago
    const ExplorerDefaultFm::Environment env = currentEnvironment();
    const ExplorerDefaultFm::Status st = ExplorerDefaultFm::status(env);
    status_ = st;
    if(st.state == State::NotDefault) {
        const QString now = st.current.valid() ? safe(st.current.name.isEmpty() ? st.current.id : st.current.name) : tr("Nenhum aplicativo definido");
        const bool ok = confirm(tr("Definir o ExplorerQt como gerenciador de arquivos padrão?"),
                                tr("O ExplorerQt passará a abrir as pastas que outros aplicativos pedirem ao sistema. Muda só o arquivo %1, da sua conta; o padrão de hoje (%2) fica guardado para reverter. Nada é desinstalado.\n\n\"Mostrar na pasta\" de outros aplicativos abre o ExplorerQt com o arquivo selecionado quando o pedido chega ao gerenciador padrão (a área de trabalho Cinnamon faz assim); um programa que atende esse serviço (org.freedesktop.FileManager1) por conta própria continua como hoje.")
                                    .arg(safe(env.mimeappsPath), now),
                                tr("Definir como padrão"));
        if(ok) {
            const ExplorerDefaultFm::Result r = ExplorerDefaultFm::setAsDefault(env);
            tell(r);
            // "Show in folder" (docs/fidelity/show-items.md): the running instance asks for org.freedesktop.FileManager1 now, not at the next start
            if(r.ok()) {
                if(auto* app = qobject_cast<Application*>(qApp); app && app->fileManager1()) {
                    app->fileManager1()->claimWhenDefaultAsync(QDBusConnection::sessionBus(), env.appId);
                }
            }
        }
    } else if(st.state == State::DefaultSetHere) {
        const bool ok = confirm(tr("Voltar ao gerenciador de arquivos anterior (%1)?").arg(previousText(st)),
                                tr("O ExplorerQt deixa de ser o padrão para abrir pastas e o arquivo %1 volta ao que era antes. Nada é desinstalado.").arg(safe(env.mimeappsPath)),
                                tr("Reverter"));
        if(ok) {
            const ExplorerDefaultFm::Result r = ExplorerDefaultFm::revert(env);
            tell(r);
            if(r.ok()) {
                if(auto* app = qobject_cast<Application*>(qApp); app && app->fileManager1()) {
                    app->fileManager1()->release();   // the program that had the name before gets it back from the bus
                }
            }
        }
    }
    busy_ = false;
    refresh();
}

void ExplorerDefaultFmBox::tell(const ExplorerDefaultFm::Result& r) {
    using ExplorerDefaultFm::Outcome;
    const QString code = r.code;
    const QString path = safe(currentEnvironment().mimeappsPath);
    const QString previousName = previousText(status_);

    QString text, info;
    if(r.outcome == Outcome::Done && code == QLatin1String("set")) {
        result_->setText(tr("Pronto: o ExplorerQt agora é o gerenciador de arquivos padrão."));
        result_->show();
        return;
    }
    if(r.outcome == Outcome::Done && code == QLatin1String("reverted")) {
        result_->setText(tr("Pronto: o gerenciador de arquivos padrão voltou a ser %1.").arg(previousName));
        result_->show();
        return;
    }
    if(code == QLatin1String("already-default") || code == QLatin1String("no-record")) return;   // the refresh shows the real state

    if(code == QLatin1String("reverted-partly") || code == QLatin1String("changed-by-others")) {
        text = tr("Outro programa já mudou o gerenciador de arquivos padrão.");
        info = tr("O ExplorerQt só desfez o que ainda era dele e não alterou o resto. Agora o padrão das pastas é: %1.")
                   .arg(safe(r.detail.isEmpty() ? tr("Nenhum aplicativo definido") : r.detail));
    } else if(code == QLatin1String("mimeapps-readonly")) {
        text = tr("O arquivo %1 é somente leitura. Nada foi alterado.").arg(path);
    } else if(code == QLatin1String("mimeapps-symlink")) {
        text = tr("O arquivo %1 é um link simbólico e o ExplorerQt não o substitui por um arquivo comum. Nada foi alterado.").arg(path);
    } else if(code == QLatin1String("mimeapps-not-file") || code == QLatin1String("mimeapps-too-large") || code == QLatin1String("config-dir-unwritable")) {
        text = tr("Não foi possível gravar em %1: o arquivo ou a pasta não aceita mudanças. Nada foi alterado.").arg(path);
    } else if(code == QLatin1String("not-installed")) {
        text = notInstalledHint(currentStatus());
    } else if(code == QLatin1String("busy")) {
        text = tr("Outra janela do ExplorerQt está mudando o padrão agora. Espere um instante e tente de novo.");
    } else if(code == QLatin1String("record-unreadable") || code == QLatin1String("backup-failed")) {
        text = tr("Não foi possível ler ou gravar o registro do padrão anterior (%1). Nada foi alterado.").arg(safe(r.detail));
    } else if(code == QLatin1String("overridden")) {
        text = tr("Outro arquivo de configuração tem prioridade e continua definindo o aplicativo das pastas (%1). O ExplorerQt desfez a tentativa e nada foi alterado.").arg(safe(r.detail));
    } else if(code == QLatin1String("gio-failed")) {
        text = tr("O sistema recusou a mudança: %1. Nada foi alterado.").arg(safe(r.detail));
    } else {   // write-failed and anything unforeseen
        text = tr("Não foi possível gravar %1.").arg(safe(r.detail.isEmpty() ? path : r.detail));
    }
    ExplorerMessageBox box(window());
    box.setObjectName(QStringLiteral("defaultFmMessage"));
    box.setSeverity(r.outcome == Outcome::Error ? ExplorerMessageBox::Severity::Critical
                    : r.outcome == Outcome::Refused ? ExplorerMessageBox::Severity::Warning
                                                    : ExplorerMessageBox::Severity::Information);
    box.setTitle(tr("Gerenciador de arquivos padrão"));
    box.setTextFormat(Qt::PlainText);
    box.setText(text);
    if(!info.isEmpty()) box.setInformativeText(info);
    box.addStandardButton(QMessageBox::Ok);
    box.setDefaultButton(QMessageBox::Ok);
    box.exec();
}

}  // namespace PCManFM
