// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfiledialog.h"

// L0 SCAFFOLD (batch FD-2a fills this file): state is stored and read back, nothing is shown, exec() returns Rejected.

#include <QMap>

namespace {
std::function<void(ExplorerFileDialog&)>& scriptHook() {
    static std::function<void(ExplorerFileDialog&)> hook;
    return hook;
}
}  // namespace

class ExplorerFileDialog::Private {
public:
    FileMode fileMode = QFileDialog::AnyFile;
    AcceptMode acceptMode = QFileDialog::AcceptOpen;
    Options options;
    QString directory;
    QUrl directoryUrl;
    QStringList nameFilters;
    QString selectedFilter;
    QString defaultSuffix;
    QMap<int, QString> labels;
    QStringList schemes{QStringLiteral("file")};
    bool confirmOverwrite = true;
    QStringList selectedFiles;
    QList<QUrl> selectedUrls;
};

ExplorerFileDialog::ExplorerFileDialog(QWidget* parent, const QString& caption, const QString& directory, const QString& filter):
    QDialog(parent),
    d(new Private) {
    setProperty("explorerFileDialog", true);   // ExplorerDialogSkin dresses it by this property (FD-3), not by qobject_cast<QFileDialog*>
    setWindowTitle(caption);
    d->directory = directory;
    if(!filter.isEmpty()) {
        setNameFilter(filter);
    }
}

ExplorerFileDialog::~ExplorerFileDialog() = default;

void ExplorerFileDialog::setFileMode(FileMode mode) { d->fileMode = mode; }
ExplorerFileDialog::FileMode ExplorerFileDialog::fileMode() const { return d->fileMode; }
void ExplorerFileDialog::setAcceptMode(AcceptMode mode) { d->acceptMode = mode; }
ExplorerFileDialog::AcceptMode ExplorerFileDialog::acceptMode() const { return d->acceptMode; }
void ExplorerFileDialog::setOption(Option option, bool on) { d->options.setFlag(option, on); }
void ExplorerFileDialog::setOptions(Options options) { d->options = options; }
ExplorerFileDialog::Options ExplorerFileDialog::options() const { return d->options; }
bool ExplorerFileDialog::testOption(Option option) const { return d->options.testFlag(option); }
void ExplorerFileDialog::setDirectory(const QString& directory) { d->directory = directory; }
void ExplorerFileDialog::setDirectory(const QUrl& directory) { d->directoryUrl = directory; d->directory = directory.toLocalFile(); }
QString ExplorerFileDialog::directoryPath() const { return d->directory; }
QUrl ExplorerFileDialog::directoryUrl() const { return QUrl::fromLocalFile(d->directory); }
void ExplorerFileDialog::selectFile(const QString&) {}
void ExplorerFileDialog::selectUrl(const QUrl&) {}
void ExplorerFileDialog::setNameFilters(const QStringList& filters) { d->nameFilters = filters; }
void ExplorerFileDialog::setNameFilter(const QString& filter) { d->nameFilters = filter.split(QStringLiteral(";;"), Qt::SkipEmptyParts); }
QStringList ExplorerFileDialog::nameFilters() const { return d->nameFilters; }
void ExplorerFileDialog::selectNameFilter(const QString& filter) { d->selectedFilter = filter; }
QString ExplorerFileDialog::selectedNameFilter() const { return d->selectedFilter; }
void ExplorerFileDialog::setDefaultSuffix(const QString& suffix) { d->defaultSuffix = suffix; }
QString ExplorerFileDialog::defaultSuffix() const { return d->defaultSuffix; }
void ExplorerFileDialog::setLabelText(DialogLabel label, const QString& text) { d->labels.insert(int(label), text); }
QString ExplorerFileDialog::labelText(DialogLabel label) const { return d->labels.value(int(label)); }
void ExplorerFileDialog::setSupportedSchemes(const QStringList& schemes) { d->schemes = schemes; }
QStringList ExplorerFileDialog::supportedSchemes() const { return d->schemes; }
void ExplorerFileDialog::setConfirmOverwrite(bool on) { d->confirmOverwrite = on; setOption(QFileDialog::DontConfirmOverwrite, !on); }
bool ExplorerFileDialog::confirmOverwrite() const { return d->confirmOverwrite; }

QStringList ExplorerFileDialog::selectedFiles() const { return d->selectedFiles; }
QList<QUrl> ExplorerFileDialog::selectedUrls() const { return d->selectedUrls; }

int ExplorerFileDialog::exec() {
    setResult(QDialog::Rejected);
    return QDialog::Rejected;
}

void ExplorerFileDialog::setScriptForTesting(std::function<void(ExplorerFileDialog&)> script) { scriptHook() = std::move(script); }

namespace {
// Common tail of every static: build, configure, run the script (tests / CLI) or exec(), report whether it was accepted.
bool runStatic(ExplorerFileDialog& dlg, QString* selectedFilter) {
    int result = QDialog::Rejected;
    if(scriptHook()) {
        scriptHook()(dlg);
        result = dlg.result();
    }
    else {
        result = dlg.exec();
    }
    if(result != QDialog::Accepted) {
        return false;
    }
    if(selectedFilter) {
        *selectedFilter = dlg.selectedNameFilter();
    }
    return true;
}
}  // namespace

QString ExplorerFileDialog::getOpenFileName(QWidget* parent, const QString& caption, const QString& dir, const QString& filter, QString* selectedFilter, Options options) {
    ExplorerFileDialog dlg(parent, caption, dir, filter);
    dlg.setFileMode(QFileDialog::ExistingFile);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(selectedFilter && !selectedFilter->isEmpty()) {
        dlg.selectNameFilter(*selectedFilter);
    }
    return runStatic(dlg, selectedFilter) && !dlg.selectedFiles().isEmpty() ? dlg.selectedFiles().constFirst() : QString();
}

QStringList ExplorerFileDialog::getOpenFileNames(QWidget* parent, const QString& caption, const QString& dir, const QString& filter, QString* selectedFilter, Options options) {
    ExplorerFileDialog dlg(parent, caption, dir, filter);
    dlg.setFileMode(QFileDialog::ExistingFiles);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(selectedFilter && !selectedFilter->isEmpty()) {
        dlg.selectNameFilter(*selectedFilter);
    }
    return runStatic(dlg, selectedFilter) ? dlg.selectedFiles() : QStringList();
}

QString ExplorerFileDialog::getSaveFileName(QWidget* parent, const QString& caption, const QString& dir, const QString& filter, QString* selectedFilter, Options options) {
    ExplorerFileDialog dlg(parent, caption, dir, filter);
    dlg.setFileMode(QFileDialog::AnyFile);
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setOptions(options);
    dlg.setConfirmOverwrite(!options.testFlag(QFileDialog::DontConfirmOverwrite));
    if(selectedFilter && !selectedFilter->isEmpty()) {
        dlg.selectNameFilter(*selectedFilter);
    }
    return runStatic(dlg, selectedFilter) && !dlg.selectedFiles().isEmpty() ? dlg.selectedFiles().constFirst() : QString();
}

QString ExplorerFileDialog::getExistingDirectory(QWidget* parent, const QString& caption, const QString& dir, Options options) {
    ExplorerFileDialog dlg(parent, caption, dir);
    dlg.setFileMode(QFileDialog::Directory);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    return runStatic(dlg, nullptr) && !dlg.selectedFiles().isEmpty() ? dlg.selectedFiles().constFirst() : QString();
}

QUrl ExplorerFileDialog::getOpenFileUrl(QWidget* parent, const QString& caption, const QUrl& dir, const QString& filter, QString* selectedFilter, Options options, const QStringList& supportedSchemes) {
    ExplorerFileDialog dlg(parent, caption, dir.toLocalFile(), filter);
    dlg.setFileMode(QFileDialog::ExistingFile);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(!supportedSchemes.isEmpty()) {
        dlg.setSupportedSchemes(supportedSchemes);
    }
    return runStatic(dlg, selectedFilter) && !dlg.selectedUrls().isEmpty() ? dlg.selectedUrls().constFirst() : QUrl();
}

QList<QUrl> ExplorerFileDialog::getOpenFileUrls(QWidget* parent, const QString& caption, const QUrl& dir, const QString& filter, QString* selectedFilter, Options options, const QStringList& supportedSchemes) {
    ExplorerFileDialog dlg(parent, caption, dir.toLocalFile(), filter);
    dlg.setFileMode(QFileDialog::ExistingFiles);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(!supportedSchemes.isEmpty()) {
        dlg.setSupportedSchemes(supportedSchemes);
    }
    return runStatic(dlg, selectedFilter) ? dlg.selectedUrls() : QList<QUrl>();
}

QUrl ExplorerFileDialog::getSaveFileUrl(QWidget* parent, const QString& caption, const QUrl& dir, const QString& filter, QString* selectedFilter, Options options, const QStringList& supportedSchemes) {
    ExplorerFileDialog dlg(parent, caption, dir.toLocalFile(), filter);
    dlg.setFileMode(QFileDialog::AnyFile);
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setOptions(options);
    dlg.setConfirmOverwrite(!options.testFlag(QFileDialog::DontConfirmOverwrite));
    if(!supportedSchemes.isEmpty()) {
        dlg.setSupportedSchemes(supportedSchemes);
    }
    return runStatic(dlg, selectedFilter) && !dlg.selectedUrls().isEmpty() ? dlg.selectedUrls().constFirst() : QUrl();
}

QUrl ExplorerFileDialog::getExistingDirectoryUrl(QWidget* parent, const QString& caption, const QUrl& dir, Options options, const QStringList& supportedSchemes) {
    ExplorerFileDialog dlg(parent, caption, dir.toLocalFile());
    dlg.setFileMode(QFileDialog::Directory);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(!supportedSchemes.isEmpty()) {
        dlg.setSupportedSchemes(supportedSchemes);
    }
    return runStatic(dlg, nullptr) && !dlg.selectedUrls().isEmpty() ? dlg.selectedUrls().constFirst() : QUrl();
}
