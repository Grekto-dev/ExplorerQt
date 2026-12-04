// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerportalpage.h"

#include "application.h"
#include "explorerdefaultfmbox.h"
#include "explorerportalelevate.h"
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
    return {ExplorerPortalOptIn::Dirs::fromEnvironment(), QCoreApplication::applicationDirPath(), QString(), QString(), QString()};
}

// The profile of this app: an injected one (tests), else the running Application's, else "default" (the app's own fallback).
QString ExplorerPortalPage::currentProfile() {
    const QString injected = currentEnvironment().profile;
    if(!injected.isEmpty()) return injected;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) {
        const QString name = app->profileName();
        if(!name.isEmpty()) return name;
    }
    return QStringLiteral("default");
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

    // ---- the default file manager of the user's account (the first thing on the page: it is the one most people come for)
    layout->addWidget(new ExplorerDefaultFmBox(body));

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
    profileLabel_ = new QLabel(tr("Perfil usado pelo diálogo:"), group);
    profileValue_ = makeLabel(QString(), group, "portalStatusProfile", true);
    profileValue_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    for(auto* l : {filesLabel, backendLabel, stateLabel, confLabel, profileLabel_}) l->setWordWrap(true);
    form->addRow(filesLabel, filesValue_);
    form->addRow(backendLabel, backendValue_);
    form->addRow(stateLabel, stateValue_);
    form->addRow(confLabel, confValue_);
    form->addRow(profileLabel_, profileValue_);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    groupLayout->addLayout(form);
    sourceNote_ = makeLabel(tr("O arquivo do sistema que serviu de base mudou desde que você ativou. Para copiar a versão nova, desative e ative de novo."), group, "portalSourceNote");
    sourceNote_->hide();
    groupLayout->addWidget(sourceNote_);

    toggleButton_ = new QPushButton(tr("Ativar"), group);
    toggleButton_->setObjectName(QStringLiteral("portalToggle"));
    profileButton_ = new QPushButton(QString(), group);
    profileButton_->setObjectName(QStringLiteral("portalUseProfile"));
    profileButton_->hide();
    auto* buttonRow = new QHBoxLayout();
    buttonRow->addWidget(toggleButton_);
    buttonRow->addWidget(profileButton_);
    buttonRow->addStretch(1);
    groupLayout->addLayout(buttonRow);
    profileNote_ = makeLabel(QString(), group, "portalProfileNote");
    profileNote_->hide();
    groupLayout->addWidget(profileNote_);
    layout->addWidget(group);
    connect(toggleButton_, &QPushButton::clicked, this, &ExplorerPortalPage::toggle);
    connect(profileButton_, &QPushButton::clicked, this, &ExplorerPortalPage::useCurrentProfile);

    // ---- the two system files: install / remove them through polkit (system password window), or the exact command for a terminal
    auto* files = new QGroupBox(tr("Arquivos do sistema"), body);
    filesBox_ = files;
    files->setObjectName(QStringLiteral("portalFilesBox"));
    auto* filesLayout = new QVBoxLayout(files);
    filesText_ = makeLabel(QString(), files, "portalFilesText");
    filesLayout->addWidget(filesText_);
    job_ = new ExplorerPortalElevate::Job(this);
    connect(job_, &ExplorerPortalElevate::Job::finished, this, &ExplorerPortalPage::onJobFinished);
    installButton_ = new QPushButton(tr("Instalar arquivos do sistema"), files);
    installButton_->setObjectName(QStringLiteral("portalInstallSystem"));
    installButton_->setAccessibleDescription(tr("Pede a senha de administrador na janela do sistema e grava os dois arquivos do sistema"));
    removeButton_ = new QPushButton(tr("Remover arquivos do sistema"), files);
    removeButton_->setObjectName(QStringLiteral("portalRemoveSystem"));
    removeButton_->setAccessibleDescription(tr("Pede a senha de administrador na janela do sistema e apaga os dois arquivos do sistema do ExplorerQt"));
    cancelButton_ = new QPushButton(tr("Cancelar o pedido"), files);
    cancelButton_->setObjectName(QStringLiteral("portalElevateCancel"));
    cancelButton_->setAccessibleDescription(tr("Interrompe a espera pela senha de administrador"));
    cancelButton_->hide();
    for(QPushButton* b : {installButton_, removeButton_, cancelButton_}) {
        auto* row = new QHBoxLayout();
        row->addWidget(b);
        row->addStretch(1);
        filesLayout->addLayout(row);
    }
    elevateState_ = makeLabel(QString(), files, "portalElevateState");
    elevateState_->hide();
    filesLayout->addWidget(elevateState_);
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
    connect(installButton_, &QPushButton::clicked, this, &ExplorerPortalPage::installClicked);
    connect(removeButton_, &QPushButton::clicked, this, &ExplorerPortalPage::removeClicked);
    connect(cancelButton_, &QPushButton::clicked, this, &ExplorerPortalPage::cancelClicked);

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

    setTabOrder(toggleButton_, profileButton_);
    setTabOrder(profileButton_, installButton_);
    setTabOrder(installButton_, removeButton_);
    setTabOrder(removeButton_, cancelButton_);
    setTabOrder(cancelButton_, filesCopy_);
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

    // The profile the other apps' dialog reads. A record made before the profile was recorded has none: that is the default profile.
    const QString recorded = st.profile.isEmpty() ? QStringLiteral("default") : st.profile;
    const QString mine = currentProfile();
    profileLabel_->setVisible(enabledNow_);
    profileValue_->setVisible(enabledNow_);
    profileValue_->setText(explorerSafeText(recorded));
    const bool canUpdate = enabledNow_ && recorded != mine && ExplorerPortalOptIn::isValidProfileName(mine);
    profileButton_->setText(tr("Usar o perfil atual (%1)").arg(explorerSafeText(mine)));
    profileButton_->setAccessibleDescription(tr("Grava o perfil deste ExplorerQt para o diálogo dos outros aplicativos; a configuração do portal não muda"));
    profileButton_->setVisible(canUpdate);

    toggleButton_->setText(enabledNow_ ? tr("Desativar") : tr("Ativar"));
    toggleButton_->setEnabled(enabledNow_ || st.health.ok());
    toggleButton_->setAccessibleDescription(enabledNow_ ? tr("Volta ao diálogo que os aplicativos usavam antes")
                                                         : st.health.ok() ? tr("Usa o diálogo do ExplorerQt nos aplicativos que usam o portal de arquivos")
                                                                          : tr("Indisponível: faltam arquivos do sistema, veja abaixo"));

    // the two destination files, as the current user sees them (/usr/share is world readable)
    const Environment env = currentEnvironment();
    const QString dpkgInfo = env.dpkgInfoDir.isEmpty() ? QStringLiteral("/var/lib/dpkg/info") : env.dpkgInfoDir;
    portalFile_ = ExplorerPortalElevate::inspect(env.dirs.portalDir + QStringLiteral("/explorerqt.portal"), dpkgInfo);
    serviceFile_ = ExplorerPortalElevate::inspect(env.dirs.dataDir + QStringLiteral("/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"), dpkgInfo);

    // the install buttons only when something is missing (and the opt-in is not already on: then "Desativar" is what matters)
    const bool needFiles = !st.health.ok() && !enabledNow_;
    setup_ = systemFilesCommand(env.appDir);
    const InstallPlan plan = installPlan();
    QString removeProblem;
    const bool canRemove = removePossible(&removeProblem);
    const bool showCommand = (needFiles || offerCommand_) && !setup_.command.isEmpty();
    if(needFiles) {
        QString text = st.health.backendExecutable || !st.health.serviceFile
                           ? tr("Faltam os arquivos do sistema que ligam o portal ao ExplorerQt. Eles ficam em /usr/share e só o administrador pode gravá-los.")
                           : tr("Os arquivos do sistema existem, mas o programa do portal que eles apontam não foi encontrado. Instalar de novo refaz o arquivo para o local certo.");
        if(plan.possible) {
            text += QLatin1Char(' ') + tr("Clique em \"Instalar arquivos do sistema\": o ExplorerQt mostra o que vai gravar, pede a sua confirmação e abre a janela de senha do sistema (polkit). O ExplorerQt nunca guarda a sua senha.");
        } else if(plan.problem == QLatin1String("no-pkexec")) {
            text += QLatin1Char(' ') + tr("Este computador não tem o pkexec (polkit), então o ExplorerQt não consegue abrir a janela de senha.");
        } else if(plan.problem == QLatin1String("prefix-unsupported")) {
            text += QLatin1Char(' ') + tr("O caminho onde o ExplorerQt está instalado tem caracteres que não são aceitos (espaços, aspas ou ..); mova a instalação para um caminho simples e abra as Preferências de novo.");
        } else if(plan.problem == QLatin1String("script-not-found")) {
            text += QLatin1Char(' ') + tr("Não encontrei os arquivos de instalação ao lado deste programa (build de desenvolvimento?). O pacote .deb já instala esses arquivos; numa cópia sem eles, use scripts/portal-system-files.sh do código-fonte (install --prefix <pasta de instalação>).");
        } else if(plan.problem == QLatin1String("prefix-refused")) {
            text += QLatin1Char(' ') + tr("O administrador só aceita instalar os arquivos para um programa que está num caminho simples e fora de pastas temporárias (/tmp, /var/tmp, /run) e com no máximo 200 caracteres; mova a instalação do ExplorerQt, por exemplo para a sua pasta pessoal, e abra as Preferências de novo.");
        } else if(plan.problem == QLatin1String("backend-missing")) {
            text += QLatin1Char(' ') + tr("Não encontrei o programa do portal desta instalação (libexec/explorerqt-portal): instalar os arquivos agora os faria apontar para o nada.");
        } else if(plan.problem == QLatin1String("foreign")) {
            text += QLatin1Char(' ') + tr("Já existe, no lugar de um desses arquivos, outro arquivo que não é do ExplorerQt (ou um link): o ExplorerQt não o sobrescreve.");
        }
        if(showCommand) {
            text += QLatin1Char(' ') + tr("Também dá para abrir um terminal e rodar o comando abaixo: ele mostra o que vai fazer, pede a sua confirmação e só então pede a senha ao sudo. Depois volte aqui; o estado se atualiza ao reabrir as Preferências.");
        }
        filesText_->setText(text);
    } else if(canRemove) {
        filesText_->setText(tr("Os arquivos do sistema do ExplorerQt estão instalados. Se você não for mais usar a opção, pode removê-los: o ExplorerQt pede a senha na janela do sistema. Com a opção ativada, desative-a antes, senão os outros aplicativos ficam sem diálogo de arquivos."));
    } else {
        filesText_->setText(QString());
    }
    filesText_->setVisible(!filesText_->text().isEmpty());
    installButton_->setVisible(needFiles && plan.possible);
    removeButton_->setVisible(canRemove);
    filesCommand_->setText(explorerSafeText(setup_.command));
    filesCommand_->setVisible(showCommand);
    filesCopy_->setVisible(showCommand);
    if(!showCommand) filesCopied_->hide();
    elevateState_->setText(resultText_);
    elevateState_->setVisible(!resultText_.isEmpty());
    applyBusy();
    filesBox_->setVisible(needFiles || canRemove || !resultText_.isEmpty() || job_->running());
}

// ---- install / remove through polkit

QString ExplorerPortalPage::elevatorProgram() const {
#ifdef EXPLORER_TEST_HOOKS
    const QString injected = currentEnvironment().elevator;
    if(!injected.isEmpty()) return injected;
#endif
    return QString::fromLatin1(ExplorerPortalElevate::kPkexec);
}

ExplorerPortalPage::InstallPlan ExplorerPortalPage::installPlan() const {
    InstallPlan plan;
    using ExplorerPortalElevate::FileState;
    if(!QFileInfo(elevatorProgram()).isExecutable()) { plan.problem = QStringLiteral("no-pkexec"); return plan; }
    if(!setup_.problem.isEmpty()) { plan.problem = setup_.problem; return plan; }
    if(!ExplorerPortalElevate::prefixIsValid(setup_.prefix)) { plan.problem = QStringLiteral("prefix-refused"); return plan; }
    if(!QFileInfo(setup_.prefix + QStringLiteral("/libexec/explorerqt-portal")).isExecutable()) { plan.problem = QStringLiteral("backend-missing"); return plan; }
    for(const FileState* f : {&portalFile_, &serviceFile_}) {
        if(f->kind == FileState::Foreign || f->kind == FileState::Symlink) { plan.problem = QStringLiteral("foreign"); return plan; }
    }
    plan.prefix = setup_.prefix;
    // what root would write (it generates both files itself from templates of its own; nothing of the user's copy is read or sent)
    const auto needs = [](const FileState& f, const QByteArray& wanted) {
        return f.kind == FileState::Absent || (f.kind == FileState::Ours && f.content != wanted);
    };
    if(!needs(portalFile_, ExplorerPortalElevate::expectedPortal()) && !needs(serviceFile_, ExplorerPortalElevate::expectedService(plan.prefix))) { plan.problem = QStringLiteral("nothing-to-do"); return plan; }
    plan.possible = true;
    return plan;
}

bool ExplorerPortalPage::removePossible(QString* problem) const {
    using ExplorerPortalElevate::FileState;
    const auto no = [&](const char* code) { if(problem) *problem = QString::fromLatin1(code); return false; };
    if(!QFileInfo(elevatorProgram()).isExecutable()) return no("no-pkexec");
    bool any = false;
    for(const FileState* f : {&portalFile_, &serviceFile_}) {
        if(f->kind == FileState::Absent) continue;
        if(f->kind != FileState::Ours) return no("not-ours");   // a file of the .deb, of somebody else, a link: never removed from here
        any = true;
    }
    return any ? true : no("nothing-to-do");
}

bool ExplorerPortalPage::confirm(const QString& text, const QString& info, const QString& acceptText, const QString& cancelText) {
    ExplorerMessageBox box(window());
    box.setObjectName(QStringLiteral("portalConfirm"));
    box.setSeverity(ExplorerMessageBox::Severity::Question);
    box.setTitle(tr("Usar este diálogo em outros aplicativos"));
    box.setTextFormat(Qt::PlainText);   // file names are text, never markup
    box.setText(text);
    box.setInformativeText(info);
    const int yes = box.addButton(acceptText, ExplorerMessageBox::Role::Accept);
    const int no = box.addButton(cancelText.isEmpty() ? tr("Cancelar") : cancelText, ExplorerMessageBox::Role::Reject);
    box.setDefaultButton(no);    // Cancelar is the default: Enter never starts the password window
    box.setEscapeButton(no);
    return box.exec() == yes;
}

void ExplorerPortalPage::applyBusy() {
    const bool running = job_->running();
    cancelButton_->setVisible(running);
    cancelButton_->setEnabled(running);
    if(busy_ || running) {
        installButton_->setEnabled(false);
        removeButton_->setEnabled(false);
        toggleButton_->setEnabled(false);
        profileButton_->setEnabled(false);
    } else {
        profileButton_->setEnabled(true);
        installButton_->setEnabled(true);
        removeButton_->setEnabled(true);
        toggleButton_->setEnabled(enabledNow_ || status_.health.ok());
    }
}

void ExplorerPortalPage::setActionResult(const QString& text, bool offerCommand) {
    resultText_ = text;
    offerCommand_ = offerCommand;
}

void ExplorerPortalPage::installClicked() {
    if(busy_ || job_->running()) return;
    busy_ = true;
    applyBusy();
    const auto done = [this] { busy_ = false; refresh(); };
    // the state may have changed since the page was drawn (somebody ran the terminal command): look again BEFORE asking anything
    refresh();
    InstallPlan plan = installPlan();
    if(!plan.possible) {
        setActionResult(plan.problem == QLatin1String("nothing-to-do") ? tr("Os arquivos do sistema já estão instalados. Nada a fazer.")
                                                                        : tr("Falhou: a instalação não pode ser feita agora (veja o texto acima). Nada foi alterado."), true);
        done();
        return;
    }
    const QString prefix = explorerSafeText(plan.prefix);
    const QString info = tr("Arquivos que serão gravados:") + QLatin1Char('\n') + explorerSafeText(QString::fromLatin1(ExplorerPortalElevate::kPortalDest)) + QLatin1Char('\n')
                         + explorerSafeText(QString::fromLatin1(ExplorerPortalElevate::kServiceDest)) + QLatin1String("\n\n")
                         + tr("Os dois arquivos valem para todos os usuários deste computador e apontam para esta instalação, em %1. O programa do portal é %1/libexec/explorerqt-portal.").arg(prefix);
    const bool yes = confirm(tr("O ExplorerQt vai pedir a senha de administrador na janela do sistema e gravar estes dois arquivos em /usr/share. São arquivos de texto inertes: não ligam nada sozinhos. Para usar o diálogo do ExplorerQt nos outros aplicativos você ainda precisa clicar em Ativar. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: instalar arquivos do portal\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Instalar aqui, no ExplorerQt."),
                             info, tr("Instalar"));
    if(!yes) {
        setActionResult(tr("Cancelado: nada foi alterado."), false);
        done();
        return;
    }
    // the box may have been open for a long time: read the files again and ask only if the plan still holds
    refresh();
    plan = installPlan();
    if(!plan.possible) {
        setActionResult(tr("Falhou: a instalação não pode ser feita agora (veja o texto acima). Nada foi alterado."), true);
        done();
        return;
    }
    setActionResult(tr("Instalando os arquivos do sistema... digite a senha na janela do sistema."), false);
    QString error;
    if(!job_->startInstall(elevatorProgram(), plan.prefix, &error)) {
        setActionResult(tr("Falhou: não foi possível preparar a instalação (%1). Nada foi alterado.").arg(explorerSafeText(error)), true);
        done();
        return;
    }
    busy_ = false;   // the running job keeps everything disabled
    refresh();
}

void ExplorerPortalPage::removeClicked() {
    if(busy_ || job_->running()) return;
    busy_ = true;
    applyBusy();
    const auto done = [this] { busy_ = false; refresh(); };
    refresh();
    if(!removePossible()) {
        setActionResult(tr("Falhou: os arquivos do sistema não podem ser removidos daqui (não são do ExplorerQt ou vêm do pacote .deb). Nada foi alterado."), false);
        done();
        return;
    }
    if(enabledNow_) {
        // measured in the spike: with the option on and the files gone, the portal looks for the ExplorerQt backend, finds nothing and does
        // not fall back to another one: other applications are left without a file dialog
        const bool disableFirst = confirm(tr("A opção está ativada. Se os arquivos do sistema forem removidos agora, os outros aplicativos ficam sem diálogo de abrir e salvar: o portal procura o ExplorerQt, não o encontra e não usa outro. Desative a opção primeiro; depois clique em Remover de novo."),
                                          QString(), tr("Desativar primeiro"));
        busy_ = false;
        if(disableFirst) toggle();
        else setActionResult(tr("Cancelado: nada foi alterado."), false);
        refresh();
        return;
    }
    const QString info = tr("Arquivos que serão removidos:") + QLatin1Char('\n') + explorerSafeText(QString::fromLatin1(ExplorerPortalElevate::kPortalDest)) + QLatin1Char('\n')
                         + explorerSafeText(QString::fromLatin1(ExplorerPortalElevate::kServiceDest));
    const bool yes = confirm(tr("O ExplorerQt vai pedir a senha de administrador na janela do sistema e apagar os arquivos do sistema do ExplorerQt que estão em /usr/share. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: remover arquivos do portal\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Remover aqui, no ExplorerQt. A opção em si (portals.conf do usuário) não muda."),
                             info, tr("Remover"));
    if(!yes) {
        setActionResult(tr("Cancelado: nada foi alterado."), false);
        done();
        return;
    }
    // the box may have been open for a long time: read the files again and ask only if they are still ours
    refresh();
    if(!removePossible() || enabledNow_) {
        setActionResult(tr("Falhou: os arquivos do sistema não podem ser removidos daqui (não são do ExplorerQt ou vêm do pacote .deb). Nada foi alterado."), false);
        done();
        return;
    }
    setActionResult(tr("Removendo os arquivos do sistema... digite a senha na janela do sistema."), false);
    QString error;
    if(!job_->startRemove(elevatorProgram(), &error)) {
        setActionResult(tr("Falhou: não foi possível iniciar a remoção (%1). Nada foi alterado.").arg(explorerSafeText(error)), false);
        done();
        return;
    }
    busy_ = false;
    refresh();
}

void ExplorerPortalPage::cancelClicked() {
    // true: pkexec was told to stop and the result follows when it ends; false: it cannot be stopped from here and the job is let go (the result
    // says so). Either way the page never waits for the process.
    if(job_->running()) job_->cancel();
}

void ExplorerPortalPage::onJobFinished(ExplorerPortalElevate::Kind kind, ExplorerPortalElevate::Result result, int exitCode, const QString& errorText) {
    using ExplorerPortalElevate::Kind;
    using ExplorerPortalElevate::Result;
    busy_ = false;
    QString text;
    bool offer = false;
    const QString line = explorerSafeText(errorText.section(QLatin1Char('\n'), 0, 0).left(200));
    switch(result) {
    case Result::Success:
        refresh();   // the state is read again by itself; the message depends on what is really there now
        if(kind == Kind::Install) {
            const bool ok = portalFile_.kind == ExplorerPortalElevate::FileState::Ours && serviceFile_.kind == ExplorerPortalElevate::FileState::Ours;
            text = ok ? tr("Concluído: os arquivos do sistema foram instalados. Nada foi ligado: para usar o diálogo do ExplorerQt nos outros aplicativos, clique em Ativar.")
                      : tr("Falhou: o comando terminou sem erro, mas os arquivos não aparecem como esperado. Confira o estado acima.");
            offer = !ok;
        } else {
            const bool ok = portalFile_.kind == ExplorerPortalElevate::FileState::Absent && serviceFile_.kind == ExplorerPortalElevate::FileState::Absent;
            text = ok ? tr("Concluído: os arquivos do sistema foram removidos.")
                      : tr("Falhou: o comando terminou sem erro, mas os arquivos ainda aparecem. Confira o estado acima.");
        }
        break;
    case Result::NotAuthorized:
        text = tr("Cancelado: a senha não foi dada ou o sistema não autorizou. Nada foi alterado.");
        break;
    case Result::NoAgent:
        text = tr("Falhou: o sistema não abriu a janela de senha (não há agente de autenticação do polkit na sessão, ou ele não respondeu). Nada foi alterado. Use o comando abaixo no terminal.");
        offer = true;
        break;
    case Result::NotStarted:
        text = tr("Falhou: não foi possível iniciar o pkexec. Nada foi alterado. Use o comando abaixo no terminal.");
        offer = true;
        break;
    case Result::Refused:
        text = kind == Kind::Install ? tr("Falhou: por segurança o administrador não gravou nada: um dos dois arquivos de destino já existe e não é do ExplorerQt (ou é do pacote .deb).")
                                     : tr("Falhou: por segurança o administrador não apagou nada: um dos dois arquivos não é do ExplorerQt, é um link ou pertence ao pacote .deb.");
        break;
    case Result::StillRunning:
        text = tr("O pedido ainda pode estar em andamento: ele já passou da janela de senha e não pode mais ser interrompido por aqui. Ele termina sozinho; reabra a página para ver o estado dos arquivos.");
        break;
    case Result::Interrupted:
        text = tr("Cancelado: o pedido foi interrompido. O estado acima mostra o que existe agora.");
        break;
    case Result::TimedOut:
        text = tr("Cancelado: ninguém respondeu à janela de senha a tempo. O estado acima mostra o que existe agora.");
        break;
    case Result::Failed:
    default:
        text = tr("Falhou (código %1). O estado acima mostra o que existe agora.").arg(exitCode);
        if(!line.isEmpty()) text += QLatin1Char(' ') + line;
        offer = true;
        break;
    }
    setActionResult(text, offer);
    refresh();
}

void ExplorerPortalPage::copyText(const QString& text, QLabel* feedback) {
    if(text.isEmpty()) return;
    QGuiApplication::clipboard()->setText(text);
    feedback->show();
}

void ExplorerPortalPage::toggle() {
    const bool enabling = !enabledNow_;
    const ExplorerPortalOptIn::Dirs dirs = currentEnvironment().dirs;
    const ExplorerPortalOptIn::Result result = enabling ? ExplorerPortalOptIn::enable(dirs, currentProfile()) : ExplorerPortalOptIn::disable(dirs);
    profileNote_->hide();
    refresh();
    showResult(result, enabling);
    if(result.outcome == ExplorerPortalOptIn::Outcome::Done && result.restartNeeded) {
        restartBox_->show();
        restartCopied_->hide();
    }
}

// A record made before the profile existed (or by another profile): only the record is rewritten, portals.conf and the backup stay.
void ExplorerPortalPage::useCurrentProfile() {
    const QString mine = currentProfile();
    const ExplorerPortalOptIn::Result result = ExplorerPortalOptIn::setProfile(currentEnvironment().dirs, mine);
    refresh();
    if(result.outcome == ExplorerPortalOptIn::Outcome::Done) {
        profileNote_->setText(tr("O diálogo dos outros aplicativos usa o perfil %1 a partir do próximo diálogo; não é preciso reiniciar o portal.").arg(explorerSafeText(mine)));
        profileNote_->show();
        return;
    }
    profileNote_->hide();
    showResult(result, true);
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
    } else if(code == QLatin1String("invalid-profile") || code == QLatin1String("no-record") || code == QLatin1String("not-enabled")) {
        text = tr("Não foi possível usar este perfil (código: %1). Nada foi alterado.").arg(explorerSafeText(code));
        pathsAreFiles = false;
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
