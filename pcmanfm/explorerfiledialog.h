// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// ExplorerFileDialog: the application's common file dialog (Open / Save as / Select folder), docs/fidelity/file-dialog-design.md section 3.
// A plain QDialog dressed by ExplorerDialogSkin (property `explorerFileDialog`), never native. The call sites swap `QFileDialog::` for
// `ExplorerFileDialog::` without touching the arguments.
//
// FD-2a (this batch) fills explorerfiledialog.cpp: the window shell. The API below is the frozen one; the additions (marked "FD-2a") are only
// new members, nothing of the frozen API changed.
//
// Window (measured on Windows 11, .state/p8/w31-ref): visible frame 706x473, opened 15 % bigger on request (812x544; minimum 611x299, only the close button, 31 px title strip, shadow);
// first position = the corner of the OWNER's visible frame + (8, 31) moved to fit the screen (no owner: centred on the screen of the pointer, an
// unmeasured choice); size and position are remembered ONLY under an explicit key (setRememberKey, like SetClientGuid); the owner is blocked
// but neither dimmed nor closed; Esc / the X / Alt+F4 reject; a 400 ms input shield swallows Enter / Space / shortcuts / presses right after the show.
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

class ExplorerFdFooter;
class ExplorerFdParts;
namespace ExplorerFd { class Fs; }

// The numbers of the opening size, outside the class so that the constants below can be computed from them.
namespace ExplorerFileDialogSize {
constexpr int kMeasuredWidth = 706, kMeasuredHeight = 473;
constexpr double kOpeningScale = 1.15;
constexpr int scaled(int measured) { return int(measured * kOpeningScale + 0.5); }
constexpr int kWidth = scaled(kMeasuredWidth), kHeight = scaled(kMeasuredHeight);
static_assert(kWidth == 812 && kHeight == 544, "the user asked for the measured 706x473 + 15 %: 812x544");
}  // namespace ExplorerFileDialogSize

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

    int exec() override;

    // ---- FD-2a additions ------------------------------------------------------------------------------------------------------------
    // Measured visible frame of the common dialog on Windows 11: 706x473. The user asked for a window 15 % BIGGER than that, so the OPENING size (when no
    // size is remembered for the key) is the measured one times kOpeningScale. Only the window grows: the measured rows (28 px), header (25), buttons
    // (88x26), footer (81/156), nav pane (154) and the minimum (611x299) are NOT scaled; the extra room goes to the list (docs/fidelity/file-dialog-compare.md).
    static constexpr int kMeasuredVisibleWidth = ExplorerFileDialogSize::kMeasuredWidth, kMeasuredVisibleHeight = ExplorerFileDialogSize::kMeasuredHeight;
    static constexpr double kOpeningScale = ExplorerFileDialogSize::kOpeningScale;
    static constexpr int scaledOpening(int measured) { return ExplorerFileDialogSize::scaled(measured); }
    static constexpr int kVisibleWidth = ExplorerFileDialogSize::kWidth, kVisibleHeight = ExplorerFileDialogSize::kHeight;   // 812 x 544
    static constexpr int kMinimumVisibleWidth = 611, kMinimumVisibleHeight = 299;
    static constexpr int kDefaultInputShieldMs = 400;
    static constexpr int kBandMinHeight = 81;                                // the footer band under the list (measured 82 px with the border)
    // Size / position memory: ONLY under an explicit key (letters, digits and "-_.{}:", at most 80 characters; anything else = no memory),
    // saved in ExplorerFd::environment().storageDir (empty = nothing is remembered). No key = the dialog opens at the default every time.
    void setRememberKey(const QString& key);
    QString rememberKey() const;
    QSize visibleSize() const;                       // the Windows-style visible frame (without the shadow margin)
    QRect visibleFrameGlobal() const;                // the same, in screen coordinates
    ExplorerFdParts* parts() const;                  // the composed children (address bar + pane + list + command bar) and the footer
    ExplorerFdFooter* footer() const;
    void setFsForTesting(const ExplorerFd::Fs* fs);  // forwarded to the footer (the stat / list seam of the tests)
    static void setInputShieldMsForTesting(int ms);
    static int inputShieldMs();
    bool inputShielded() const;                      // inside the first inputShieldMs() after a show
    void accept() override;                          // what Enter / the accept button do: the footer resolves, asks, then the dialog finishes
    void setVisible(bool visible) override;

protected:
    bool event(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void done(int result) override;
    bool focusNextPrevChild(bool next) override;   // Tab / Shift+Tab walk the MEASURED order (Nome, Tipo, Abrir, Cancelar, Subir ... lista)

Q_SIGNALS:
    void fileSelected(const QString& file);
    void filesSelected(const QStringList& files);
    void currentChanged(const QString& path);
    void directoryEntered(const QString& directory);
    void filterSelected(const QString& filter);

private:
    class Private;
    class Shield;
    std::unique_ptr<Private> d;
};
