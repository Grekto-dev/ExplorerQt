// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerportalpage.h"

#include "explorermessagebox.h"
#include "explorersafetext.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QGuiApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

#include <memory>

namespace PCManFM {

namespace {

std::unique_ptr<ExplorerPortalPage::Environment> g_environment;

// Plain-text label (never rich text: it shows paths), wrapped, optional LTR (paths and commands stay left-to-right in a mirrored layout).
QLabel* makeLabel(const QString& text, QWidget* parent, const char* objectName, bool ltr = false) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QString::fromLatin1(objectName));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    if(ltr) {
        label->setLayoutDirection(Qt::LeftToRight);
        label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    }
    return label;
}

QString shellWord(const QString& word) {
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_./:@%+=,-]+$"));
    if(safe.match(word).hasMatch()) return word;
    QString quoted = word;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

// File names in a message: one per line, each one cleaned (a line break inside a name must not fake a second path).
QString safePaths(const QString& detail) {
    QStringList lines;
    const QStringList raw = detail.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for(const QString& line : raw) lines << explorerSafeText(line);
    return lines.join(QLatin1Char('\n'));
}

}  // namespace

void ExplorerPortalPage::setEnvironmentForTesting(const Environment* environment) {
    g_environment.reset(environment ? new Environment(*environment) : nullptr);
}

ExplorerPortalPage::Environment ExplorerPortalPage::currentEnvironment() {
    if(g_environment) return *g_environment;
    return {ExplorerPortalOptIn::Dirs::fromEnvironment(), QCoreApplication::applicationDirPath()};
}

ExplorerPortalPage::SystemFilesCommand ExplorerPortalPage::systemFilesCommand(const QString& appDir) {
    SystemFilesCommand out;
    // appDir is <prefix>/libexec for the .deb (/opt/explorerqt) and for the rootless copy (~/.local/opt/explorerqt/<version>)
    QString prefix = QDir::cleanPath(appDir + QStringLiteral("/.."));
    const QString relative = QStringLiteral("/share/explorerqt/portal/portal-system-files.sh");
    if(appDir.isEmpty() || !QFileInfo(prefix + relative).isFile()) {
        out.problem = QStringLiteral("script-not-found");
        return out;
    }
    // The system file keeps the Exec= path forever: for a copy behind a `current` link use the link, which survives an update.
    const QFileInfo parent(QFileInfo(prefix).absolutePath() + QStringLiteral("/current"));
    if(parent.isSymLink() && parent.canonicalFilePath() == QFileInfo(prefix).canonicalFilePath()) prefix = parent.absoluteFilePath();
    out.prefix = prefix;
    out.script = prefix + relative;
    // The script accepts only these characters in --prefix (no blanks, no "..").
    static const QRegularExpression accepted(QStringLiteral("^/[A-Za-z0-9_./-]+$"));
    if(!accepted.match(prefix).hasMatch() || prefix.contains(QStringLiteral(".."))) {
        out.problem = QStringLiteral("prefix-unsupported");
        return out;
    }
    out.command = shellWord(out.script) + QStringLiteral(" install --prefix ") + shellWord(prefix);
    return out;
}

ExplorerPortalPage::ExplorerPortalPage(QWidget* parent) : QScrollArea(parent) {
    setObjectName(QStringLiteral("portalPage"));
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);   // the buttons are the tab stops; the area follows them (ensureWidgetVisible)
    viewport()->setAutoFillBackground(false);

    auto* body = new QWidget(this);
    body->setObjectName(QStringLiteral("portalBody"));
    body->setAutoFillBackground(false);
    auto* layout = new QVBoxLayout(body);

    // ---- what it is, in plain words
    auto* group = new QGroupBox(tr("Usar este diálogo em outros aplicativos"), body);
    group->setObjectName(QStringLiteral("portalGroup"));
    auto* groupLayout = new QVBoxLayout(group);
    groupLayout->addWidget(makeLabel(tr("Hoje só o ExplorerQt usa o diálogo próprio de Abrir e Salvar. Ao ativar esta opção, os aplicativos que pedem esse diálogo ao portal de arquivos do sistema passam a mostrar o do ExplorerQt."), group, "portalIntro"));
    groupLayout->addWidget(makeLabel(tr("Vale só para aplicativos que usam o portal de arquivos: os do Flatpak e os aplicativos GTK ou Qt com o portal ativo. Os demais continuam com o diálogo que já usam, e não dá para garantir de antemão que um aplicativo específico use o portal."), group, "portalScope"));
    groupLayout->addWidget(makeLabel(tr("É opcional e reversível: o ExplorerQt guarda uma cópia do arquivo de configuração do portal (se você já tinha um), altera só o arquivo indicado abaixo e, ao desativar, devolve-o como estava. Nada é gravado enquanto você não ativar. A ação vale na hora, sem esperar o OK."), group, "portalReversible"));

    // ---- real state
    auto* form = new QFormLayout();
    auto* filesLabel = new QLabel(tr("Arquivos do sistema:"), group);
    filesValue_ = makeLabel(QString(), group, "portalStatusFiles");
    auto* backendLabel = new QLabel(tr("Programa do portal:"), group);
    backendValue_ = makeLabel(QString(), group, "portalStatusBackend");
    auto* stateLabel = new QLabel(tr("Estado:"), group);
    stateValue_ = makeLabel(QString(), group, "portalStatusState");
    auto* confLabel = new QLabel(tr("Arquivo que será alterado:"), group);
    confValue_ = makeLabel(QString(), group, "portalStatusConf", true);
    confValue_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    for(auto* l : {filesLabel, backendLabel, stateLabel, confLabel}) l->setWordWrap(true);
    form->addRow(filesLabel, filesValue_);
    form->addRow(backendLabel, backendValue_);
    form->addRow(stateLabel, stateValue_);
    form->addRow(confLabel, confValue_);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    groupLayout->addLayout(form);
    sourceNote_ = makeLabel(tr("O arquivo do sistema que serviu de base mudou desde que você ativou. Para copiar a versão nova, desative e ative de novo."), group, "portalSourceNote");
    sourceNote_->hide();
    groupLayout->addWidget(sourceNote_);

    toggleButton_ = new QPushButton(tr("Ativar"), group);
    toggleButton_->setObjectName(QStringLiteral("portalToggle"));
    auto* buttonRow = new QHBoxLayout();
    buttonRow->addWidget(toggleButton_);
    buttonRow->addStretch(1);
    groupLayout->addLayout(buttonRow);
    layout->addWidget(group);
    connect(toggleButton_, &QPushButton::clicked, this, &ExplorerPortalPage::toggle);

    // ---- the two system files are missing: the exact command, never run by the program
    auto* files = new QGroupBox(tr("Arquivos do sistema"), body);
    filesBox_ = files;
    files->setObjectName(QStringLiteral("portalFilesBox"));
    auto* filesLayout = new QVBoxLayout(files);
    filesText_ = makeLabel(QString(), files, "portalFilesText");
    filesLayout->addWidget(filesText_);
    filesCommand_ = makeLabel(QString(), files, "portalFilesCommand", true);
    filesCommand_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    filesCommand_->setAccessibleName(tr("Comando para instalar os arquivos do sistema"));
    filesLayout->addWidget(filesCommand_);
    auto* filesRow = new QHBoxLayout();
    filesCopy_ = new QPushButton(tr("Copiar comando"), files);
    filesCopy_->setObjectName(QStringLiteral("portalFilesCopy"));
    filesCopy_->setAccessibleDescription(tr("Copia o comando que instala os arquivos do sistema"));
    filesCopied_ = makeLabel(tr("Comando copiado."), files, "portalFilesCopied");
    filesCopied_->hide();
    filesRow->addWidget(filesCopy_);
    filesRow->addWidget(filesCopied_);
    filesRow->addStretch(1);
    filesLayout->addLayout(filesRow);
    files->hide();
    layout->addWidget(files);
    connect(filesCopy_, &QPushButton::clicked, this, [this] { copyText(setup_.command, filesCopied_); });

    // ---- after an enable/disable: the portal reads its configuration only when it starts
    auto* restart = new QGroupBox(tr("Reinício do portal"), body);
    restartBox_ = restart;
    restart->setObjectName(QStringLiteral("portalRestartBox"));
    auto* restartLayout = new QVBoxLayout(restart);
    restartLayout->addWidget(makeLabel(tr("Para a mudança valer, encerre e inicie a sessão ou rode este comando no terminal. O ExplorerQt não reinicia o portal por você (um diálogo aberto nesse instante seria fechado)."), restart, "portalRestartText"));
    auto* restartCommand = makeLabel(QString::fromLatin1(ExplorerPortalOptIn::kRestartCommand), restart, "portalRestartCommand", true);
    restartCommand->setTextInteractionFlags(Qt::TextSelectableByMouse);
    restartCommand->setAccessibleName(tr("Comando para reiniciar o portal"));
    restartLayout->addWidget(restartCommand);
    auto* restartRow = new QHBoxLayout();
    auto* restartCopy = new QPushButton(tr("Copiar comando"), restart);
    restartCopy->setObjectName(QStringLiteral("portalRestartCopy"));
    restartCopy->setAccessibleDescription(tr("Copia o comando que reinicia o portal"));
    restartCopied_ = makeLabel(tr("Comando copiado."), restart, "portalRestartCopied");
    restartCopied_->hide();
    restartRow->addWidget(restartCopy);
    restartRow->addWidget(restartCopied_);
    restartRow->addStretch(1);
    restartLayout->addLayout(restartRow);
    restart->hide();
    layout->addWidget(restart);
    connect(restartCopy, &QPushButton::clicked, this, [this] { copyText(QString::fromLatin1(ExplorerPortalOptIn::kRestartCommand), restartCopied_); });

    layout->addStretch(1);
    setWidget(body);

    setTabOrder(toggleButton_, filesCopy_);
    setTabOrder(filesCopy_, restartCopy);
}

void ExplorerPortalPage::showEvent(QShowEvent* event) {
    QScrollArea::showEvent(event);
    if(!filesValue_->property("portalRead").toBool()) refresh();   // the first time the page is on screen; not when the dialog opens on another page
}

void ExplorerPortalPage::refresh() {
    filesValue_->setProperty("portalRead", true);
    updateStatus(ExplorerPortalOptIn::status(currentEnvironment().dirs));
}

void ExplorerPortalPage::updateStatus(const ExplorerPortalOptIn::Status& st) {
    using ExplorerPortalOptIn::Mode;
    status_ = st;
    const bool installed = st.health.portalFile && st.health.serviceFile;
    filesValue_->setText(installed ? tr("instalados") : st.health.portalFile || st.health.serviceFile ? tr("incompletos") : tr("não instalados"));
    backendValue_->setText(st.health.backendExecutable ? tr("encontrado") : tr("não encontrado"));
    backendValue_->setToolTip(st.health.backendPath.isEmpty() ? QString() : explorerSafeText(st.health.backendPath));
    QString state;
    if(st.problem == QLatin1String("state-corrupt")) state = tr("o registro do ExplorerQt está ilegível");
    else if(st.mode == Mode::Enabled) state = tr("ativado");
    else if(st.mode == Mode::ModifiedByOthers) state = tr("ativado, mas o arquivo foi alterado por outro programa (o ExplorerQt não mexe nele)");
    else state = tr("desativado");
    stateValue_->setText(state);
    enabledNow_ = st.mode == Mode::Enabled || st.mode == Mode::ModifiedByOthers;
    const QString conf = explorerSafeText(st.targetConf);
    confValue_->setText(conf);
    confValue_->setToolTip(conf);
    sourceNote_->setVisible(st.baseSourceChanged);

    toggleButton_->setText(enabledNow_ ? tr("Desativar") : tr("Ativar"));
    toggleButton_->setEnabled(enabledNow_ || st.health.ok());
    toggleButton_->setAccessibleDescription(enabledNow_ ? tr("Volta ao diálogo que os aplicativos usavam antes")
                                                         : st.health.ok() ? tr("Usa o diálogo do ExplorerQt nos aplicativos que usam o portal de arquivos")
                                                                          : tr("Indisponível: faltam arquivos do sistema, veja abaixo"));

    // the command only when something is missing (and the opt-in is not already on: then "Desativar" is what matters)
    const bool needFiles = !st.health.ok() && !enabledNow_;
    if(needFiles) {
        setup_ = systemFilesCommand(currentEnvironment().appDir);
        QString text = st.health.backendExecutable || !st.health.serviceFile
                           ? tr("Faltam os arquivos do sistema que ligam o portal ao ExplorerQt. Eles ficam em /usr/share e só o administrador pode gravá-los, por isso o ExplorerQt não os instala: ele nunca usa sudo nem escreve em /usr.")
                           : tr("Os arquivos do sistema existem, mas o programa do portal que eles apontam não foi encontrado. Rodar o comando abaixo de novo refaz o arquivo para o local certo. O ExplorerQt nunca usa sudo nem escreve em /usr.");
        if(setup_.problem.isEmpty()) {
            text += QLatin1Char(' ') + tr("Abra um terminal e rode o comando abaixo: ele mostra o que vai fazer, pede a sua confirmação e só então pede a senha ao sudo. Depois volte aqui; o estado se atualiza ao reabrir as Preferências.");
        } else if(setup_.problem == QLatin1String("prefix-unsupported")) {
            text += QLatin1Char(' ') + tr("O caminho onde o ExplorerQt está instalado tem caracteres que o script não aceita (espaços, aspas ou ..); mova a instalação para um caminho simples e abra as Preferências de novo.");
        } else {
            text += QLatin1Char(' ') + tr("Não encontrei o script portal-system-files.sh ao lado deste programa. O pacote .deb já instala esses arquivos; numa cópia sem o script, use scripts/portal-system-files.sh do código-fonte (install --prefix <pasta de instalação>).");
        }
        filesText_->setText(text);
        filesCommand_->setText(explorerSafeText(setup_.command));
        filesCommand_->setVisible(!setup_.command.isEmpty());
        filesCopy_->setVisible(!setup_.command.isEmpty());
        filesCopied_->hide();
    }
    filesBox_->setVisible(needFiles);
}

void ExplorerPortalPage::copyText(const QString& text, QLabel* feedback) {
    if(text.isEmpty()) return;
    QGuiApplication::clipboard()->setText(text);
    feedback->show();
}

void ExplorerPortalPage::toggle() {
    const bool enabling = !enabledNow_;
    const ExplorerPortalOptIn::Dirs dirs = currentEnvironment().dirs;
    const ExplorerPortalOptIn::Result result = enabling ? ExplorerPortalOptIn::enable(dirs) : ExplorerPortalOptIn::disable(dirs);
    refresh();
    showResult(result, enabling);
    if(result.outcome == ExplorerPortalOptIn::Outcome::Done && result.restartNeeded) {
        restartBox_->show();
        restartCopied_->hide();
    }
}

void ExplorerPortalPage::showResult(const ExplorerPortalOptIn::Result& r, bool enabling) {
    using ExplorerPortalOptIn::Outcome;
    if(r.outcome == Outcome::Done) return;
    const QString code = r.code;
    // nothing to tell: the state shown above is already right
    if(code == QLatin1String("already-enabled") || code == QLatin1String("not-enabled")) return;

    QString text;
    bool pathsAreFiles = true;
    QString forgetHint;
    const QString forget = (status_.health.backendPath.isEmpty() ? QStringLiteral("explorerqt-portal") : explorerSafeText(status_.health.backendPath)) + QStringLiteral(" --forget");
    if(code == QLatin1String("files-not-installed")) {
        text = tr("Os arquivos do sistema do ExplorerQt não estão todos instalados. Nada foi alterado.");
    } else if(code == QLatin1String("modified-by-others")) {
        text = tr("O arquivo de configuração do portal foi alterado por outro programa depois que o ExplorerQt o gravou. Para não perder as suas mudanças, o ExplorerQt não mexeu em nada.");
        forgetHint = tr("Confira o arquivo. Se quiser que o ExplorerQt esqueça o que registrou, sem tocar no arquivo, rode no terminal: %1").arg(forget);
    } else if(code == QLatin1String("target-is-symlink")) {
        text = tr("O arquivo de configuração do portal é um link simbólico (talvez gerenciado por outra ferramenta). O ExplorerQt não o substitui. Nada foi alterado.");
    } else if(code == QLatin1String("target-unreadable")) {
        text = tr("Não foi possível ler o arquivo de configuração do portal (talvez sem permissão). Nada foi alterado.");
    } else if(code == QLatin1String("target-too-large")) {
        text = tr("O arquivo de configuração do portal é grande demais para ser editado com segurança. Nada foi alterado.");
    } else if(code == QLatin1String("config-dir-not-a-directory")) {
        text = tr("Existe um arquivo no lugar da pasta de configuração do portal. Nada foi alterado.");
    } else if(code == QLatin1String("file-chooser-none")) {
        text = tr("A configuração do portal tem o seletor de arquivos desligado de propósito. O ExplorerQt não muda isso. Nada foi alterado.");
    } else if(code == QLatin1String("busy")) {
        text = tr("Outro processo está ativando ou desativando isto agora. Tente de novo em instantes.");
        pathsAreFiles = false;
    } else if(code == QLatin1String("backup-failed")) {
        text = tr("Não foi possível guardar a cópia de segurança do arquivo de configuração do portal (talvez sem permissão). Por isso nada foi alterado.");
    } else if(code == QLatin1String("write-failed")) {
        text = tr("Não foi possível gravar o arquivo (talvez sem permissão). O arquivo original não foi perdido.");
    } else if(code == QLatin1String("state-write-failed")) {
        text = tr("Não foi possível gravar o registro do ExplorerQt (talvez sem permissão). Nada foi alterado.");
    } else if(code == QLatin1String("state-corrupt")) {
        text = tr("O registro que o ExplorerQt mantém desta opção está ilegível. Nada foi alterado.");
        forgetHint = tr("Confira o arquivo de configuração do portal e, depois, rode no terminal: %1").arg(forget);
    } else if(code == QLatin1String("restore-failed")) {
        text = tr("A cópia de segurança não confere com o registro; por segurança o arquivo de configuração do portal não foi tocado.");
    } else if(code == QLatin1String("already-configured")) {
        text = tr("O arquivo de configuração do portal já usa o ExplorerQt, por uma edição feita à mão. Nada foi gravado e o ExplorerQt não vai desfazer essa edição.");
    } else if(code == QLatin1String("stale-record")) {
        text = tr("O arquivo já tinha voltado ao que era antes. O registro antigo do ExplorerQt foi limpo.");
    } else {
        text = enabling ? tr("Não foi possível ativar (código: %1). Nada foi alterado.").arg(explorerSafeText(code))
                        : tr("Não foi possível desativar (código: %1). Nada foi alterado.").arg(explorerSafeText(code));
        pathsAreFiles = !r.detail.isEmpty();
    }
    QString info;
    if(pathsAreFiles && !r.detail.isEmpty()) {
        info = (code == QLatin1String("files-not-installed") ? tr("Arquivos que faltam:") : tr("Arquivo:")) + QLatin1Char('\n') + safePaths(r.detail);
    }
    if(!forgetHint.isEmpty()) info += (info.isEmpty() ? QString() : QStringLiteral("\n\n")) + forgetHint;

    ExplorerMessageBox box(window());
    box.setObjectName(QStringLiteral("portalMessage"));
    box.setSeverity(r.outcome == Outcome::Error ? ExplorerMessageBox::Severity::Critical
                    : r.outcome == Outcome::Refused ? ExplorerMessageBox::Severity::Warning
                                                    : ExplorerMessageBox::Severity::Information);
    box.setTitle(tr("Usar este diálogo em outros aplicativos"));
    box.setTextFormat(Qt::PlainText);   // file names are text, never markup
    box.setText(text);
    box.setInformativeText(info);
    box.addStandardButton(QMessageBox::Ok);
    box.setDefaultButton(QMessageBox::Ok);
    box.exec();
}

}  // namespace PCManFM
