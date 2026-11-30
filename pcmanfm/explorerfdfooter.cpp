// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdfooter.h"

// L0 SCAFFOLD (batch FD-2c fills this file): state is stored and read back, no child widgets yet; submit() does nothing.

class ExplorerFdFooter::Private {
public:
    ExplorerFd::FileMode fileMode = ExplorerFd::FileMode::AnyFile;
    ExplorerFd::AcceptMode acceptMode = ExplorerFd::AcceptMode::AcceptOpen;
    QString directory;
    QString fileName;
    QList<ExplorerFd::NameFilter> filters;
    int currentFilter = -1;
    QString defaultSuffix;
    bool confirmOverwrite = true;
    ExplorerFd::Policy policy;
    const ExplorerFd::Fs* fs = nullptr;
};

ExplorerFdFooter::ExplorerFdFooter(QWidget* parent): QWidget(parent), d(new Private) {}
ExplorerFdFooter::~ExplorerFdFooter() = default;

void ExplorerFdFooter::setFileMode(ExplorerFd::FileMode mode) { d->fileMode = mode; }
void ExplorerFdFooter::setAcceptMode(ExplorerFd::AcceptMode mode) { d->acceptMode = mode; }
void ExplorerFdFooter::setDirectory(const QString& path) { d->directory = path; }
QString ExplorerFdFooter::directory() const { return d->directory; }
void ExplorerFdFooter::setFileName(const QString& text) { d->fileName = text; }
QString ExplorerFdFooter::fileName() const { return d->fileName; }
void ExplorerFdFooter::setNameFilters(const QList<ExplorerFd::NameFilter>& filters) { d->filters = filters; }
void ExplorerFdFooter::setCurrentFilter(int index) { d->currentFilter = index; }
int ExplorerFdFooter::currentFilter() const { return d->currentFilter; }
void ExplorerFdFooter::setDefaultSuffix(const QString& suffix) { d->defaultSuffix = suffix; }
void ExplorerFdFooter::setConfirmOverwrite(bool on) { d->confirmOverwrite = on; }
void ExplorerFdFooter::setPolicy(const ExplorerFd::Policy& policy) { d->policy = policy; }
void ExplorerFdFooter::setFs(const ExplorerFd::Fs* fs) { d->fs = fs; }
void ExplorerFdFooter::setLabelText(QFileDialog::DialogLabel, const QString&) {}
void ExplorerFdFooter::setSelectionFromView(const QStringList&) {}

QComboBox* ExplorerFdFooter::nameCombo() const { return nullptr; }
QComboBox* ExplorerFdFooter::typeCombo() const { return nullptr; }
QPushButton* ExplorerFdFooter::acceptButton() const { return nullptr; }
QPushButton* ExplorerFdFooter::cancelButton() const { return nullptr; }

void ExplorerFdFooter::submit() {}

// ---- temporary RED stubs of the additions (replaced by the real implementation) ----
int ExplorerFdFooter::heightFor(ExplorerFd::FileMode, ExplorerFd::AcceptMode) { return 0; }
QString ExplorerFdFooter::typedFilter() const { return QString(); }
QSize ExplorerFdFooter::sizeHint() const { return QWidget::sizeHint(); }
bool ExplorerFdFooter::suggestionsOpen() const { return false; }
QStringList ExplorerFdFooter::suggestions() const { return QStringList(); }
int ExplorerFdFooter::suggestionRow() const { return -1; }
QWidget* ExplorerFdFooter::suggestionPopup() const { return nullptr; }
void ExplorerFdFooter::setBoxShieldMsForTesting(int) {}
int ExplorerFdFooter::boxShieldMs() { return 0; }
void ExplorerFdFooter::setCompletionTimeoutMsForTesting(int) {}
void ExplorerFdFooter::paintEvent(QPaintEvent*) {}
void ExplorerFdFooter::resizeEvent(QResizeEvent*) {}
void ExplorerFdFooter::changeEvent(QEvent*) {}
bool ExplorerFdFooter::eventFilter(QObject*, QEvent*) { return false; }
void ExplorerFdFooter::hideEvent(QHideEvent*) {}
