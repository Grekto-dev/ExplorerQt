// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include "explorerdialogchrome.h"

#include <QDateTime>
#include <QDialog>
#include <QString>
#include <QVector>
#include <functional>

class QLabel;
class QCheckBox;
class QPushButton;

// "Substituir ou Ignorar Arquivos" / "Arquivo em Uso" of the Windows 11 copy dialog (measured on the VM, see docs/fidelity/transfer-dialog.md),
// shown by ExplorerTransferDialog in place of the upstream rename dialog. Same window chrome as the progress dialog.
class ExplorerConflictDialog : public QDialog {
    Q_OBJECT
public:
    // Back = Esc on the comparison list (the Windows page returns to the three-choice page; the three-choice page itself cancels on Esc).
    enum class Result { Cancel, Replace, Skip, KeepBoth, DecideEach, Retry, Back };
    enum class Kind { Single, Multiple, Error };
    struct FileFacts {
        QString name;           // file name
        QString folder;         // name of its folder ("src", "dst1")
        quint64 size = 0;
        QDateTime modified;
    };

    // One conflicting file of the comparison list; `key` identifies it for the engine (the destination path).
    struct ConflictItem {
        QString key;
        FileFacts source, dest;
    };
    // Per-file decision taken in the list: Replace (only the source box), Skip (only the destination box, none, or hidden by
    // "Ignorar N arquivos com mesma data e tamanho"), KeepBoth (both boxes: the copy gets a number), Cancel is never per file.
    struct Decision {
        QString key;
        Result result = Result::Skip;
    };
    // Shows the Windows comparison list page for `items` (a single file or all of them). Continue = "Continuar" (`decisions` is filled,
    // one per item, in order), Cancel = Cancelar / close button, Back = Esc. Test seam: a script replaces the window.
    enum class ListOutcome { Cancel, Continue, Back };
    static ListOutcome decideEach(const QVector<ConflictItem>& items, QVector<Decision>* decisions, QWidget* parent = nullptr);
    struct Script {
        std::function<ListOutcome(const QVector<ConflictItem>&, QVector<Decision>*)> list;
        std::function<Result(Kind)> choicePage;   // the three-choice pages (replaces exec()); Result::Cancel when empty
    };
    static void setScriptForTesting(const Script* script);

    // Summary line: "Copiando 1 item de <a>src</a> para <a>dst1</a>" (rich text, names already escaped).
    static ExplorerConflictDialog* single(const QString& summaryHtml, const FileFacts& src, const FileFacts& dest, QWidget* parent = nullptr);
    static ExplorerConflictDialog* multiple(const QString& summaryHtml, int count, QWidget* parent = nullptr);
    // Error page (Arquivo em Uso, permission, other): `title`, `message`, optional file facts; buttons Tentar novamente / Cancelar.
    static ExplorerConflictDialog* error(const QString& title, const QString& message, const FileFacts& file, QWidget* parent = nullptr);

    Result result() const { return result_; }
    Kind kind() const { return kind_; }
    // The comparison page "Conflito de Arquivo" for this one file (checkboxes of the versions to keep); returns Cancel when dismissed
    // (Cancelar / close button), Back on Esc. Same list page as decideEach(), with a single row.
    Result compare();
    // Runs the page: exec(), or the test script's answer. The result is stored in result().
    void run();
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

class QAbstractButton;
class QScrollBar;

// "Conflito de Arquivo 1" / "N Conflitos de arquivo no Total" (measured on the VM, docs/fidelity/transfer-dialog.md section 4): ONE list for
// every conflicting file with a check box per version (source / destination) in each row, a tri-state header box per column,
// "Ignorar N arquivos com mesma data e tamanho" (hides the identical pairs; they are skipped) and Continuar / Cancelar.
class ExplorerConflictListDialog : public QDialog {
    Q_OBJECT
public:
    using Item = ExplorerConflictDialog::ConflictItem;
    using Outcome = ExplorerConflictDialog::ListOutcome;
    static constexpr int kWidth = 528, kHeight = 525;
    static constexpr int kListTop = 144, kListHeight = 337, kRowPitch = 104;

    ExplorerConflictListDialog(const QVector<Item>& items, QWidget* parent = nullptr);

    Outcome outcome() const { return outcome_; }
    // One decision per item, in order (see ExplorerConflictDialog::Decision).
    QVector<ExplorerConflictDialog::Decision> decisions() const;
    ExplorerDialogChrome* chrome() const { return chrome_; }

    // State, for the tests and the accessibility value of the rows.
    int itemCount() const { return items_.size(); }
    int visibleItemCount() const;
    int identicalCount() const;
    bool keepSource(int item) const;
    bool keepDestination(int item) const;
    void setKeep(int item, bool source, bool destination);
    bool ignoreIdentical() const;
    void setIgnoreIdentical(bool on);
    Qt::CheckState sourceHeaderState() const;
    Qt::CheckState destinationHeaderState() const;
    QAbstractButton* sourceHeaderBox() const { return sourceAll_; }
    QAbstractButton* destinationHeaderBox() const { return destAll_; }
    QAbstractButton* ignoreBox() const { return ignore_; }
    QPushButton* continueButton() const { return continue_; }
    QPushButton* cancelButton() const { return cancel_; }
    QWidget* listView() const { return list_; }
    int scrollOffset() const;
    void scrollTo(int offset);
    // Row geometry in the list view's coordinates (what is painted): box rectangles of a visible row, -1 when the row is hidden.
    QRect boxRect(int item, bool source) const;
    void hoverRowForTesting(int item);   // sets the tooltip of an elided name (what the pointer does)
    static QString titleFor(int count);
    static QString dateText(const QDateTime& t);

protected:
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void reject() override;

private:
    friend class ConflictListView;
    void applyTheme();
    void syncHeaders();
    void finish(Outcome o);
    QVector<Item> items_;
    Outcome outcome_ = Outcome::Cancel;
    ExplorerDialogChrome* chrome_;
    QLabel* headline_;
    QLabel* sub_;
    QAbstractButton* sourceAll_;
    QAbstractButton* destAll_;
    QAbstractButton* ignore_;
    QWidget* list_;
    QPushButton* continue_;
    QPushButton* cancel_;
    QLabel* sourcePrefix_;
    QLabel* sourceFolder_;
    QLabel* destPrefix_;
    QLabel* destFolder_;
    void layoutHeaderLabels();
};
