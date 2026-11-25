// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include "explorerdialogchrome.h"

#include <QDateTime>
#include <QDialog>
#include <QString>

class QLabel;
class QCheckBox;
class QPushButton;

// "Substituir ou Ignorar Arquivos" / "Arquivo em Uso" of the Windows 11 copy dialog (measured on the VM, see docs/fidelity/transfer-dialog.md),
// shown by ExplorerTransferDialog in place of the upstream rename dialog. Same window chrome as the progress dialog.
class ExplorerConflictDialog : public QDialog {
    Q_OBJECT
public:
    enum class Result { Cancel, Replace, Skip, KeepBoth, DecideEach, Retry };
    enum class Kind { Single, Multiple, Error };
    struct FileFacts {
        QString name;           // file name
        QString folder;         // name of its folder ("src", "dst1")
        quint64 size = 0;
        QDateTime modified;
    };

    // Summary line: "Copiando 1 item de <a>src</a> para <a>dst1</a>" (rich text, names already escaped).
    static ExplorerConflictDialog* single(const QString& summaryHtml, const FileFacts& src, const FileFacts& dest, QWidget* parent = nullptr);
    static ExplorerConflictDialog* multiple(const QString& summaryHtml, int count, QWidget* parent = nullptr);
    // Error page (Arquivo em Uso, permission, other): `title`, `message`, optional file facts; buttons Tentar novamente / Cancelar.
    static ExplorerConflictDialog* error(const QString& title, const QString& message, const FileFacts& file, QWidget* parent = nullptr);

    Result result() const { return result_; }
    Kind kind() const { return kind_; }
    // The comparison page "Conflito de Arquivo" (checkboxes of the versions to keep); returns Cancel when dismissed.
    Result compare();
    // Name for "keep both": "name (2).ext", the first free number is chosen by the caller (it knows the destination).
    static QString numberedName(const QString& name, int number);

    ExplorerDialogChrome* chrome() const { return chrome_; }
    int optionCount() const { return int(options_.size()); }
    QPushButton* optionButton(int i) const;
    QPushButton* retryButton() const { return retry_; }
    QPushButton* cancelButton() const { return cancel_; }
    QString headline() const;
    void setCompareChoiceForTesting(bool keepSource, bool keepDestination);

protected:
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void reject() override;

private:
    ExplorerConflictDialog(Kind kind, const QString& title, const QString& summaryHtml, const QString& headline, QWidget* parent);
    void addOption(Result result, const QString& text, int glyph);
    void applyTheme();
    void finish(Result r);
    void moveHighlight(int delta);

    Kind kind_;
    Result result_ = Result::Cancel;
    ExplorerDialogChrome* chrome_;
    QLabel* summary_ = nullptr;
    QLabel* headline_ = nullptr;
    QList<QPushButton*> options_;
    QList<Result> optionResults_;
    QPushButton* retry_ = nullptr;
    QPushButton* cancel_ = nullptr;
    QLabel* preview_ = nullptr;
    QLabel* facts_ = nullptr;
    FileFacts src_, dest_;
    bool keepSource_ = false, keepDestination_ = false, haveCompareTestChoice_ = false;
    int highlight_ = 0;
    int footerY_ = 0;
};
