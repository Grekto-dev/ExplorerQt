// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include "explorerdialogchrome.h"

#include <QDateTime>
#include <QDialog>
#include <QElapsedTimer>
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
    // Buttons of the error page: retry or give up the whole operation; the same plus "Ignorar" (skip this item); a bare "OK" (critical: nothing to choose).
    enum class ErrorChoices { RetryCancel, RetrySkipCancel, SkipCancel, OkOnly };
    struct FileFacts {
        QString name;           // file name
        QString folder;         // name of its folder ("src", "dst1")
        quint64 size = 0;
        QDateTime modified;
    };

    // Summary line: "Copiando 1 item de <a>src</a> para <a>dst1</a>" (rich text, names already escaped).
    static ExplorerConflictDialog* single(const QString& summaryHtml, const FileFacts& src, const FileFacts& dest, QWidget* parent = nullptr);
    // `atLeast`: the count is only a lower bound (the walk was cut short): "pelo menos N".
    static ExplorerConflictDialog* multiple(const QString& summaryHtml, int count, QWidget* parent = nullptr, bool atLeast = false);
    // Error page (Arquivo em Uso, permission, other): `title`, `message`, optional file facts; buttons Tentar novamente / Cancelar.
    static ExplorerConflictDialog* error(const QString& title, const QString& message, const FileFacts& file, QWidget* parent = nullptr,
                                       ErrorChoices choices = ErrorChoices::RetryCancel);

    Result result() const { return result_; }
    Kind kind() const { return kind_; }
    // The comparison page "Conflito de Arquivo" (checkboxes of the versions to keep); returns Cancel when dismissed.
    Result compare();
    // Name for "keep both": "name (2).ext", the first free number is chosen by the caller (it knows the destination).
    // A leading dot is part of the name (".bashrc" -> ".bashrc (2)"), "a.tar.gz" keeps its double extension ("a (2).tar.gz"), a folder has no extension ("a.2026" -> "a.2026 (2)").
    static QString numberedName(const QString& name, int number, bool directory = false);
    // Same rule on the raw bytes of a file name (names need not be valid UTF-8; nothing is decoded or re-encoded).
    static QByteArray numberedNameBytes(const QByteArray& name, int number, bool directory = false);

    // A page opens by itself, so a click or Enter aimed at the previous page (double click on "Substituir") can land on it: every
    // click / Enter / Space that would answer is ignored for this long after the page is shown (Esc, X and keyboard navigation are not).
    static constexpr int kDefaultInputShieldMs = 400;
    static void setInputShieldMsForTesting(int ms);
    static int inputShieldMs();

    ExplorerDialogChrome* chrome() const { return chrome_; }
    int optionCount() const { return int(options_.size()); }
    QPushButton* optionButton(int i) const;
    QPushButton* retryButton() const { return retry_; }
    QPushButton* cancelButton() const { return cancel_; }
    QPushButton* skipButton() const { return skip_; }
    // Index of the option that has the focus (= the highlighted row = the one Enter/Space act on), -1 when another widget has it.
    int focusedOption() const;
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
    void moveFocus(int delta);
    void focusSafeOption();
    bool inputShielded() const;

    Kind kind_;
    Result result_ = Result::Cancel;
    ExplorerDialogChrome* chrome_;
    QLabel* summary_ = nullptr;
    QLabel* headline_ = nullptr;
    QList<QPushButton*> options_;
    QList<Result> optionResults_;
    QPushButton* retry_ = nullptr;
    QPushButton* cancel_ = nullptr;
    QPushButton* skip_ = nullptr;
    QLabel* preview_ = nullptr;
    QLabel* facts_ = nullptr;
    FileFacts src_, dest_;
    bool keepSource_ = false, keepDestination_ = false, haveCompareTestChoice_ = false;
    int footerY_ = 0;
    QElapsedTimer shownAt_;   // started by showEvent: see inputShielded()
};
