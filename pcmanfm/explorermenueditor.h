// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// "Personalizar menu de contexto": the dedicated window that edits the context-menu configuration (explorermenuconfig.h).
//   * an independent, non-modal top-level window (like Properties): the Options dialog stays usable, several windows of the file manager can
//     keep working, and the effect of Aplicar is visible in the next context menu of any window;
//   * rounded corners through the shared ExplorerWindowShape helper, light/dark, resizable, geometry remembered;
//   * every change is an undoable step on a working copy; nothing reaches the disk before Aplicar/OK;
//   * standard entries (padlock) can be moved but never removed or edited; custom entries/submenus/separators are free;
//   * Importar validates first and asks for confirmation (listing every command it brings) before anything is changed; nothing is executed.
#include "explorerframeddialog.h"
#include "explorermenuconfig.h"
#include "explorermenustore.h"
#include "explorerwindowshape.h"
#include <QDialog>
#include <QList>
#include <QPointer>
#include <QTreeWidget>
#include <functional>

class QAbstractButton;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QSplitter;
class QTabBar;
class QTabWidget;

namespace PCManFM {

// Tree whose drops are NOT performed by Qt: it only reports where the item was dropped; the editor applies the move to the model
// (so the rules - standard entries only at the root, depth limit - hold for the mouse as for the buttons).
class ExplorerMenuTree : public QTreeWidget {
    Q_OBJECT
public:
    using QTreeWidget::QTreeWidget;
    // Where a drop at `pos` would go: parent id ("" = root) and index among the parent's children. False when nowhere.
    bool dropTarget(const QPoint& pos, DropIndicatorPosition indicator, QString* parentId, int* index) const;
Q_SIGNALS:
    void dropRequested(const QString& id, const QString& parentId, int index);
protected:
    void dropEvent(QDropEvent* event) override;
public:
    // What Qt's own indicator would be at a viewport position (2 px bands above/below a row, the rest "on" it): used by dropEvent and by tests.
    DropIndicatorPosition indicatorAt(const QPoint& pos) const;
    // Test support: performs a whole drag-and-drop of `id` onto `pos` through the real drag events. True when a drop was requested.
    bool simulateDrop(const QString& id, const QPoint& viewportPos);
};

class ExplorerMenuImportDialog;

class ExplorerMenuEditor : public QDialog {
    Q_OBJECT
public:
    explicit ExplorerMenuEditor(QWidget* owner = nullptr);
    ~ExplorerMenuEditor() override;
    // Opens the window (one at a time: an open one is raised).
    static ExplorerMenuEditor* showFor(QWidget* owner);

    // ---- state ----------------------------------------------------------------------------------------------------------------
    const ExplorerMenuConfig::Config& config() const { return working_; }
    void setConfig(const ExplorerMenuConfig::Config& config);          // replaces the working copy, clears the undo history
    ExplorerMenuConfig::Surface surface() const { return surface_; }
    void setSurface(ExplorerMenuConfig::Surface surface);
    bool dirty() const;
    bool canUndo() const { return pos_ > 0; }
    bool canRedo() const { return pos_ + 1 < history_.size(); }
    QString selectedId() const;
    bool selectEntry(const QString& id);
    QStringList problems() const;                                      // messages of the entries that block Aplicar (empty = fine)

    // ---- operations (buttons, shortcuts and tests use the same ones) -----------------------------------------------------------
    void undo();
    void redo();
    bool apply();                                                      // writes the store; false (and a visible message) on failure
    void restoreDefaults(bool confirmed = false);                      // asks first unless `confirmed`
    bool moveEntry(const QString& id, const QString& newParentId, int index);
    bool moveUp();
    bool moveDown();
    bool indent();                                                     // Avançar nível: into the previous sibling submenu
    bool outdent();                                                    // Recuar nível: out of the parent submenu
    QString addEntry(bool submenu = false);                            // returns the new id
    QString addChildEntry();                                           // a command inside the selected submenu
    QString addSeparator();
    QString duplicateSelected();
    bool removeSelected();                                             // false for a standard entry
    bool exportTo(const QString& path, ExplorerMenuConfig::ExportScope scope, QString* error = nullptr);
    // Reads and validates `path`; shows the review dialog (or the error list) without blocking and returns it (null when the file is unusable).
    ExplorerMenuImportDialog* importFile(const QString& path);
    void importConfig(const ExplorerMenuConfig::Config& imported, ExplorerMenuConfig::ImportMode mode);   // what the review dialog's OK does

    // The file on disk changed since this window read it (another window or process wrote it): what Aplicar does about it.
    enum class Conflict { Cancel, Reload, Overwrite };
    static void setConflictHandler(std::function<Conflict(QWidget* parent)> handler);

    // Hooks for tests: replace the question boxes / the message of failures.
    static void setConfirmHandler(std::function<bool(QWidget* parent, const QString& title, const QString& text)> handler);
    static QString argsToText(const QStringList& args);
    static QStringList textToArgs(const QString& text);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void changeEvent(QEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;
    void reject() override;
    void done(int) override;

private:
    struct Panel;
    void buildUi();
    void buildPanel(QWidget* page);
    void applyTheme();
    void rebuildTree(const QString& selectId = QString());
    void refreshButtons();
    void refreshPanel();
    void refreshPreview();
    void refreshProblems();
    void commit();
    void commitPanel();
    bool confirm(const QString& title, const QString& text);
    void message(const QString& text, bool error = true);
    void onExport();
    void onImport();
    void saveGeometryState();
    void restoreGeometryState();
    Qt::Edges edgesAt(const QPoint& pos) const;
    QList<ExplorerMenuConfig::Entry>& rootList() { return working_.layout(surface_); }

    void attachToModal(QWidget* modal);                                // transient window of an application-modal dialog (exempt from its input block)
    void reloadFromDisk();
    Conflict askConflict();

    ExplorerMenuConfig::Config working_, applied_;
    ExplorerMenuStore::Fingerprint openedFp_;                          // the file as this window last read/wrote it: another writer is detected by comparing
    QPointer<QWidget> modalOwner_;
    QList<ExplorerMenuConfig::Config> history_;
    int pos_ = 0;
    ExplorerMenuConfig::Surface surface_ = ExplorerMenuConfig::Surface::Item;
    bool rebuilding_ = false;
    bool loadingPanel_ = false;
    bool closing_ = false;
    int radius_ = 8;
    ExplorerWindowShape::Chrome chrome_ = ExplorerWindowShape::Chrome::Mask;
    bool dark_ = false;
    QWidget* title_ = nullptr;
    QWidget* closeBtn_ = nullptr;
    QLabel* banner_ = nullptr;
    QLabel* status_ = nullptr;
    QTabBar* surfaceTabs_ = nullptr;
    ExplorerMenuTree* tree_ = nullptr;
    QSplitter* splitter_ = nullptr;
    QTabWidget* rightTabs_ = nullptr;
    QTreeWidget* preview_ = nullptr;
    QPushButton *okButton_ = nullptr, *applyButton_ = nullptr, *cancelButton_ = nullptr;
    Panel* panel_ = nullptr;
    QHash<QString, QTreeWidgetItem*> items_;
    QPointer<ExplorerMenuImportDialog> import_;
    bool geometryRestored_ = false;
};

// The confirmation step of an import: what the file holds, a warning, every command it would add, the mode. Nothing has been changed yet.
class ExplorerMenuImportDialog : public ExplorerFramedDialog {
    Q_OBJECT
public:
    ExplorerMenuImportDialog(const QString& fileName, const ExplorerMenuConfig::ParseResult& parsed, QWidget* parent);
    ExplorerMenuConfig::ImportMode mode() const;
    const ExplorerMenuConfig::Config& imported() const { return parsed_.config; }
    QTreeWidget* commandTree() const { return commands_; }
    QPlainTextEdit* detailPane() const { return detail_; }
    QCheckBox* understood() const { return understood_; }
    QPushButton* importButton() const { return import_; }
    QString summary() const;
    bool needsAcknowledgement() const { return !commandList_.isEmpty(); }
protected:
    void showEvent(QShowEvent*) override;
private:
    void adjustToContents();
    ExplorerMenuConfig::ParseResult parsed_;
    QList<ExplorerMenuConfig::CommandInfo> commandList_;
    QTreeWidget* commands_ = nullptr;
    QPlainTextEdit* detail_ = nullptr;
    QList<int> sectionStart_;                                          // document position of each command's section in the panel
    QCheckBox* understood_ = nullptr;
    QPushButton* import_ = nullptr;
    QAbstractButton *merge_ = nullptr, *replace_ = nullptr;
    QLabel* summary_ = nullptr;
};

// Shows the Folder Options "Personalizar menu de contexto…" window for `owner`.
void showExplorerMenuEditor(QWidget* owner);

}  // namespace PCManFM
