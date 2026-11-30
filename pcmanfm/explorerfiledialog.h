// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// ExplorerFileDialog: the application's common file dialog (Open / Save as / Select folder), docs/fidelity/file-dialog-design.md section 3.
// A plain QDialog dressed by ExplorerDialogSkin (property `explorerFileDialog`), never native. The call sites swap `QFileDialog::` for
// `ExplorerFileDialog::` without touching the arguments.
//
// L0 SCAFFOLD: the API below is FROZEN (batch FD-2a fills explorerfiledialog.cpp). exec() returns Rejected, so every static returns the
// "cancelled" value (QString() / empty list / QUrl()) until FD-2a lands.
//
// Test / CLI hook: setScriptForTesting(script) makes the statics run `script(dialog)` INSTEAD of exec(); the script drives the real dialog
// (selectFile, accept(), reject(), ...). The statics read the result afterwards exactly as they would after exec().
#include <QDialog>
#include <QFileDialog>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <memory>

class ExplorerFileDialog : public QDialog {
    Q_OBJECT
public:
    using FileMode = QFileDialog::FileMode;          // AnyFile, ExistingFile, ExistingFiles, Directory
    using AcceptMode = QFileDialog::AcceptMode;      // AcceptOpen, AcceptSave
    using Option = QFileDialog::Option;
    using Options = QFileDialog::Options;
    using DialogLabel = QFileDialog::DialogLabel;    // LookIn, FileName, FileType, Accept, Reject

    explicit ExplorerFileDialog(QWidget* parent = nullptr, const QString& caption = QString(), const QString& directory = QString(), const QString& filter = QString());
    ~ExplorerFileDialog() override;

    // state (same names as QFileDialog)
    void setFileMode(FileMode mode);
    FileMode fileMode() const;
    void setAcceptMode(AcceptMode mode);
    AcceptMode acceptMode() const;
    void setOption(Option option, bool on = true);
    void setOptions(Options options);
    Options options() const;
    bool testOption(Option option) const;
    void setDirectory(const QString& directory);
    void setDirectory(const QUrl& directory);
    QString directoryPath() const;
    QUrl directoryUrl() const;
    void selectFile(const QString& nameOrPath);
    void selectUrl(const QUrl& url);
    void setNameFilters(const QStringList& filters);
    void setNameFilter(const QString& filter);       // accepts ";;"
    QStringList nameFilters() const;
    void selectNameFilter(const QString& filter);
    QString selectedNameFilter() const;
    void setDefaultSuffix(const QString& suffix);    // without the dot ("txt"); Save only; never duplicates an extension that is there
    QString defaultSuffix() const;
    void setLabelText(DialogLabel label, const QString& text);   // the caller's text is shown as PlainText
    QString labelText(DialogLabel label) const;
    void setSupportedSchemes(const QStringList& schemes);        // "file" by default
    QStringList supportedSchemes() const;
    void setConfirmOverwrite(bool on);               // = !DontConfirmOverwrite
    bool confirmOverwrite() const;

    // result: only read after accepted
    QStringList selectedFiles() const;
    QList<QUrl> selectedUrls() const;

    // statics: signatures identical to QFileDialog's
    static QString getOpenFileName(QWidget* parent = nullptr, const QString& caption = QString(), const QString& dir = QString(),
                                   const QString& filter = QString(), QString* selectedFilter = nullptr, Options options = Options());
    static QStringList getOpenFileNames(QWidget* parent = nullptr, const QString& caption = QString(), const QString& dir = QString(),
                                        const QString& filter = QString(), QString* selectedFilter = nullptr, Options options = Options());
    static QString getSaveFileName(QWidget* parent = nullptr, const QString& caption = QString(), const QString& dir = QString(),
                                   const QString& filter = QString(), QString* selectedFilter = nullptr, Options options = Options());
    static QString getExistingDirectory(QWidget* parent = nullptr, const QString& caption = QString(), const QString& dir = QString(),
                                        Options options = Options(QFileDialog::ShowDirsOnly));
    static QUrl getOpenFileUrl(QWidget* parent = nullptr, const QString& caption = QString(), const QUrl& dir = QUrl(),
                               const QString& filter = QString(), QString* selectedFilter = nullptr, Options options = Options(),
                               const QStringList& supportedSchemes = QStringList());
    static QList<QUrl> getOpenFileUrls(QWidget* parent = nullptr, const QString& caption = QString(), const QUrl& dir = QUrl(),
                                       const QString& filter = QString(), QString* selectedFilter = nullptr, Options options = Options(),
                                       const QStringList& supportedSchemes = QStringList());
    static QUrl getSaveFileUrl(QWidget* parent = nullptr, const QString& caption = QString(), const QUrl& dir = QUrl(),
                               const QString& filter = QString(), QString* selectedFilter = nullptr, Options options = Options(),
                               const QStringList& supportedSchemes = QStringList());
    static QUrl getExistingDirectoryUrl(QWidget* parent = nullptr, const QString& caption = QString(), const QUrl& dir = QUrl(),
                                        Options options = Options(QFileDialog::ShowDirsOnly), const QStringList& supportedSchemes = QStringList());

    // hook of the tests and of the CLI: while set, the statics call `script(dialog)` instead of exec(). An empty function clears it.
    static void setScriptForTesting(std::function<void(ExplorerFileDialog&)> script);

    int exec() override;                             // L0: returns Rejected

Q_SIGNALS:
    void fileSelected(const QString& file);
    void filesSelected(const QStringList& files);
    void currentChanged(const QString& path);
    void directoryEntered(const QString& directory);
    void filterSelected(const QString& filter);

private:
    class Private;
    std::unique_ptr<Private> d;
};
