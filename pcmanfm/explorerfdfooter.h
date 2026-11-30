// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// File dialog, footer: "File name" (editable combo) + "Type" (filters) + Open / Save / Select folder and Cancel buttons + autocomplete + boxes
// (docs/fidelity/file-dialog-design.md 3.2, FD-2c).
//
// L0 SCAFFOLD: interface only (batch FD-2c fills explorerfdfooter.cpp). The footer turns what the user typed into ExplorerFd::Resolved
// (explorerfdcore.h), shows the ExplorerMessageBox of overwrite / not found / invalid name, and only then emits acceptRequested.
#include "explorerfdcore.h"

#include <QFileDialog>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>

class QComboBox;
class QPushButton;

class ExplorerFdFooter : public QWidget {
    Q_OBJECT
public:
    explicit ExplorerFdFooter(QWidget* parent = nullptr);
    ~ExplorerFdFooter() override;

    void setFileMode(ExplorerFd::FileMode mode);
    void setAcceptMode(ExplorerFd::AcceptMode mode);
    void setDirectory(const QString& path);                 // folder the typed text is resolved against
    QString directory() const;
    void setFileName(const QString& text);                  // "File name" field
    QString fileName() const;
    void setNameFilters(const QList<ExplorerFd::NameFilter>& filters);
    void setCurrentFilter(int index);
    int currentFilter() const;
    void setDefaultSuffix(const QString& suffix);
    void setConfirmOverwrite(bool on);
    void setPolicy(const ExplorerFd::Policy& policy);
    void setFs(const ExplorerFd::Fs* fs);                   // null = ExplorerFd::Fs::real(); the seam of the tests
    void setLabelText(QFileDialog::DialogLabel label, const QString& text);   // PlainText
    void setSelectionFromView(const QStringList& absolutePaths);   // fills "File name" (several names between quotes)

    QComboBox* nameCombo() const;
    QComboBox* typeCombo() const;
    QPushButton* acceptButton() const;
    QPushButton* cancelButton() const;

    void submit();                                          // what Enter / the accept button do: resolve, ask, then acceptRequested

Q_SIGNALS:
    void acceptRequested(const QStringList& paths);         // final, confirmed, in return order
    void rejectRequested();
    void directoryChanged(const QString& path);             // a typed folder was resolved: navigate there
    void filterChanged(int index);                          // the "Type" combo, or a typed wildcard
    void typedTextChanged(const QString& text);

private:
    class Private;
    std::unique_ptr<Private> d;
};
