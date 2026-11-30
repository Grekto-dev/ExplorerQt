// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// File dialog, footer: "File name" (editable combo) + "Type" (filters) + Open / Save / Select folder and Cancel buttons + autocomplete + boxes
// (docs/fidelity/file-dialog-design.md 3.2, FD-2c).
//
// The footer turns what the user typed into ExplorerFd::Resolved (explorerfdcore.h), shows the ExplorerMessageBox of overwrite / not found /
// invalid name, and only then emits acceptRequested. What it returns is the REAL name (the paths of the core's Resolved); only what it SHOWS
// (the field filled from the view, the boxes) goes through explorerSafeText.
//
// Geometry (logical px at 100 %, measured on Windows 11 pt-BR): the footer is as wide as the dialog's client area and heightFor(mode, accept)
// high: 81 (Open and Select folder: one strip #F0F0F0 / #383838) or 156 (Save: the Name / Type rows on the upper block, 56 px of button
// strip below). The owner gives it that height (setFixedHeight is applied by the footer itself when the mode changes).
//
// Additions to the L0 interface (all compatible): heightFor, typedFilter + wildcardApplied (a typed "*.txt" + Enter is NOT one of the
// combo's filters, so filterChanged(index) cannot carry it), the suggestion accessors and the test seams at the end.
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
    // null = ExplorerFd::Fs::real(); the seam of the tests. The object must outlive the footer AND the completion workers it started
    // (a worker may be stuck in a hung folder: it is abandoned, never killed).
    void setFs(const ExplorerFd::Fs* fs);
    void setLabelText(QFileDialog::DialogLabel label, const QString& text);   // PlainText
    // Fills "File name" from the list's selection (given in LIST order; several names between quotes, the one at `focusIndex` first; -1 = none).
    void setSelectionFromView(const QStringList& absolutePaths, int focusIndex = -1);

    QComboBox* nameCombo() const;
    QComboBox* typeCombo() const;
    QPushButton* acceptButton() const;
    QPushButton* cancelButton() const;
    QPushButton* foldersLink() const;                       // Save as: "Ocultar pastas" / "Procurar Pasta" (hidden in the other modes)
    bool foldersHidden() const;
    void setFoldersHidden(bool hidden);                     // the link's state; the OWNER hides the list and shrinks the window (foldersToggled)

    void submit();                                          // what Enter / the accept button do: resolve, ask, then acceptRequested

    // Height the footer has in this mode (81 / 156 logical px; the 1 px frame border of the dialog comes below).
    static int heightFor(ExplorerFd::FileMode mode, ExplorerFd::AcceptMode accept);
    QString typedFilter() const;                            // the last typed wildcard ("*.log"), empty when none
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;                 // the width under which the footer would overlap or cut something (grows with the font)
    int heightNow() const;                                  // heightFor() at the measured size; taller when the font needs it

    // Autocomplete popup (tests and the owner's focus rules).
    bool suggestionsOpen() const;
    QStringList suggestions() const;                        // the names listed (display text, without the folder part typed)
    int suggestionRow() const;                              // highlighted row, -1 = none
    QWidget* suggestionPopup() const;                       // null until the first one opened

    // Test seams.
    static void setBoxShieldMsForTesting(int ms);           // input shield of the boxes, default 400 ms (0 = off)
    static int boxShieldMs();
    static void setCompletionTimeoutMsForTesting(int ms);   // a folder that does not list within this is given up (default 4000)

Q_SIGNALS:
    void foldersToggled(bool hidden);                       // the "Ocultar pastas" link was used (or reset by a mode change)
    void acceptRequested(const QStringList& paths);         // final, confirmed, in return order
    void rejectRequested();
    void directoryChanged(const QString& path);             // a typed folder was resolved: navigate there
    void filterChanged(int index);                          // the "Type" combo (a user choice)
    void wildcardApplied(const QString& pattern);           // a typed "*.txt" + Enter: filter the list with it (the field keeps the text, selected)
    void typedTextChanged(const QString& text);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;     // the size grip (lower right) shows its cursor and resizes the window
    void mousePressEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool event(QEvent* event) override;   // ApplicationPaletteChange does not reach changeEvent()
    bool eventFilter(QObject* watched, QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

public:
    QRect gripRect() const;                                 // where the size grip is, in footer coordinates
    static QSize gripSize();
private:
    class Private;
    std::unique_ptr<Private> d;
};
