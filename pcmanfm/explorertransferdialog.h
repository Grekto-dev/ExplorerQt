// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once

#include <fileoperationdialog.h>
#include <fileoperation.h>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QWidget>
#include <QVector>
#include <QByteArrayList>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <memory>
#include "explorertransfercontroller.h"
#include "explorerfileprompts.h"
#include "explorerdialogchrome.h"
#include "explorerconflictdialog.h"
#include <QHash>
#include <QSet>

class ExplorerSpeedGraph;

// Presentation-only subclass: libfm-qt still owns the operation and its
// conflict/error handlers. Pause is exposed only when the live job confirms support.
class ExplorerTransferDialog final : public Fm::FileOperationDialog {
    Q_OBJECT
public:
    explicit ExplorerTransferDialog(Fm::FileOperation* operation);
    ~ExplorerTransferDialog() override;
    void setSourceFiles(const Fm::FilePathList& files) override;
    // The folder a conflict page / the comparison list names for `file` ("Arquivos de <folder>"): the folder's name, and "Lixeira" for an item of the bin
    // (whose folder, trash:///, has no name of its own). Public so a test can ask it of a synthetic item.
    static QString conflictFolderName(const Fm::FileInfo& file);
    void setDestPath(const Fm::FilePath& destination) override;
    void setPrepared() override;
    void setCurFile(QString file) override;
    void setPercent(unsigned int percent) override;
    void setDataTransferred(std::uint64_t finished, std::uint64_t total) override;
    void setFilesProcessed(std::uint64_t finished, std::uint64_t total) override;
    void setRemainingTime(unsigned int seconds) override;
    // Windows-style conflict ("Substituir ou Ignorar Arquivos") and error ("Arquivo em Uso") pages instead of the upstream dialogs.
    Fm::FileOperationJob::FileExistsAction askRename(const Fm::FileInfo& src, const Fm::FileInfo& dest, Fm::FilePath& newDest) override;
    Fm::Job::ErrorAction error(GError* err, Fm::Job::ErrorSeverity severity) override;

    // One point of the speed graph: x = fraction of the total bytes already
    // transferred, y = average rate over the interval since the previous
    // sample. Only ever derived from real byte counters.
    // intervalSeconds is the time the sample covers (bytes = bytesPerSecond * intervalSeconds), kept so
    // decimation conserves bytes.
    struct SpeedSample { double fraction; double bytesPerSecond; double intervalSeconds = 0; };
    // Records a sample from a real (bytes, total, elapsed ms) observation.
    // Returns false (and records nothing) for non-advancing time or bytes.
    bool recordSpeedSample(std::uint64_t bytes, std::uint64_t total, qint64 atMs);
    QVector<SpeedSample> speedSamples() const;
    // Result of the folder-aware collision count: `collisions` is exact unless `truncated`, then it is only a lower bound.
    struct CollisionCount {
        int collisions = 0;
        int visited = 0;          // entries read (every one, whether or not it exists in the destination)
        bool truncated = false;   // the walk stopped at the entry limit or the time budget
    };
    // Folder-aware count of the files that already exist in the destination under the same relative name (what "Substituir todos" would
    // overwrite, subfolders included). Raw byte paths. The walk runs on the GUI thread while the job waits, so BOTH bounds apply to every
    // entry read: `maxVisited` entries (0 = unlimited) and `budgetMs` milliseconds (<= 0 = unlimited); past either the count stops.
    static CollisionCount countCollisions(const QByteArrayList& sourcePaths, const QByteArray& destinationDir, int maxVisited = 20000, int budgetMs = 150);
    // Test seam: the limits the conflict page uses for the announced count.
    void setCollisionLimitsForTesting(int maxVisited, int budgetMs) { collisionMaxVisited_ = maxVisited; collisionBudgetMs_ = budgetMs; }
    // Identity of one conflict for the engine: the SOURCE and the destination, as raw path bytes (Latin-1 view of them, so nothing is lost for
    // names that are not UTF-8 and two different byte strings never share a key). Two sources with the same name that collide with the same
    // destination (a search result: /a/x.txt and /b/x.txt) are two conflicts, each with its own decision. Paths are cleaned ("//", trailing "/").
    static QString conflictKey(const QByteArray& source, const QByteArray& destination);
    // Where "Manter ambos" puts the incoming file: the first free "name (N).ext" next to `existing` (byte-exact name, any scheme).
    static Fm::FilePath keepBothTarget(const Fm::FilePath& existing, bool directory);
    // Test seam: replaces the elapsed-time source used by setDataTransferred() (ms since the dialog started).
    void setClockForTesting(std::function<qint64()> clockMs) { clockMs_ = std::move(clockMs); }
    // Maps the controller state to title/bar/glyphs; refreshPauseState() feeds it
    // from the live controller, tests drive the pure mapping directly.
    void applyTransferState(ExplorerTransferController::State state, bool pauseAcknowledged);
    // The pause button exists for the user only when the live job advertised it.
    void setPauseAvailable(bool available);
    bool detailsExpanded() const;
    // "Menos/Mais detalhes" is remembered between operations and runs (file transfer-dialog.conf in the application config
    // directory, or EXPLORER_TRANSFER_DIALOG_CONF). setDetailsExpanded() stores it unless `remember` is false.
    void setDetailsExpanded(bool expanded, bool remember = true);
    static bool rememberedDetailsExpanded();
    static void forgetRememberedDetails();
    // Theme of the window (dark / light); the dialog follows the application palette, tests and captures force it.
    bool darkTheme() const { return dark_; }
    void setDarkTheme(bool dark);
    ExplorerSpeedGraph* speedGraph() const;
    ExplorerDialogChrome* chrome() const { return chrome_; }
    // True while the operation has not announced its items yet ("Descobrindo itens").
    bool discovering() const { return !prepared_; }

    void reject() override;

    // The delete / recycle windows ("Excluindo N itens de f4", items mode) open about 1.2 s after the operation starts, like Windows' (measured
    // 1.11-1.40 s after the confirmation, w11-ref/5-excluindo): libfm shows its window at 1.0 s (SHOW_DLG_DELAY), so show() of these windows waits
    // kExtraShowDelayMs more, and an operation that ends meanwhile never shows one (libfm deletes the window that was never shown). An error or a
    // conflict page, and showNow(), show it at once. Copy / move windows are not delayed (their delay was not measured).
    static constexpr int kExtraShowDelayMs = 200;
    static void setExtraShowDelayMs(int ms);        // tests; kExtraShowDelayMs by default
    void showNow();
    void setVisible(bool visible) override;
    bool showPending() const { return showTimer_ && showTimer_->isActive(); }

protected:
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;

private Q_SLOTS:
    void toggleDetails();
    void togglePause();
    void refreshPauseState();

private:
    void relayout();
    void applyTheme();
    void updateTitle();
    void updatePresentation();
    void updateDetailTexts();
    QString summaryHtml() const;
    struct NameCollisions { int count = 1; bool atLeast = false; };
    NameCollisions countNameCollisions() const;
    void feedItems(std::uint64_t done, std::uint64_t total, qint64 now);
    // `truncated` (optional): the entry limit / time budget stopped the list short, so it is only the first part of the collisions.
    QVector<ExplorerConflictDialog::ConflictItem> collectCollisions(bool* truncated = nullptr) const;
    Fm::FileOperationJob::FileExistsAction engineAction(int decision, const Fm::FileInfo& dest, Fm::FilePath& newDest) const;
    QWidget* content_;
    QLabel* summary_;
    QLabel* progressText_;
    QLabel* detailName_;
    QLabel* detailRemaining_;
    QLabel* detailItems_;
    QProgressBar* progress_;
    QWidget* separator_;
    ExplorerSpeedGraph* graph_;
    QPushButton* detailsButton_;
    QPushButton* pauseButton_;
    QPushButton* cancelButton_;
    ExplorerDialogChrome* chrome_ = nullptr;
    ExplorerTransferController* controller_ = nullptr;
    QPointer<Fm::FileOperation> operation_;
    QPointer<Fm::FileOperationJob> backendJob_;   // tracked, never a possibly dangling FileOperation::job_
    QString sourceName_;
    QString destinationName_;
    QString currentFileName_;
    QString verb_ = tr("Copiando");
    Fm::FilePathList sourcePaths_;
    Fm::FilePath destinationPath_;
    bool showsDestination_ = true;
    bool expanded_ = false;
    bool pauseAvailable_ = false;
    bool paused_ = false;
    bool pausing_ = false;
    bool cancelRequested_ = false;
    bool prepared_ = false;
    bool dark_ = true;
    bool placed_ = false;
    bool itemsMode_ = false;   // delete / recycle: graph and rate in items per second
    QTimer* showTimer_ = nullptr;     // the pending (delayed) show of a delete / recycle window
    bool shownOnce_ = false;
    // Items the trash job could not take because they are too large for the Recycle Bin and that the user agreed to delete permanently: deleted
    // when the operation ends WITHOUT a cancel (ExplorerFilePrompts::deleteAfterOperation); every way of giving the operation up cancels the list
    // (abandonTooLarge) -- an explicit state, shared with the handler of finished().
    std::shared_ptr<PCManFM::DeferredDeletes> tooLarge_;
    void abandonTooLarge() { if(tooLarge_) tooLarge_->cancel(); }
    bool conflictAsked_ = false;
    bool decideEach_ = false;
    int collisionMaxVisited_ = 20000;
    int collisionBudgetMs_ = 150;
    Fm::FileOperationJob::FileExistsAction conflictDefault_ = Fm::FileOperationJob::CANCEL;
    QHash<QString, ExplorerConflictDialog::Result> planned_;   // decisions of the comparison list, by conflictKey(source, destination)
    QSet<QByteArray> replacedDestinations_;                    // destinations a planned Replace already wrote: a second Replace on them is not honoured
    unsigned int percent_ = 0;
    unsigned int remainingSeconds_ = 0;
    bool haveEstimate_ = false;      // libfm has given a non-zero estimate: a later 0 means "almost done", not "calculating"
    QString barStyle_;               // last style sheet applied to the bar (re-polishing is not free)
    bool samplesDirty_ = true;       // the graph model must be rebuilt
    std::uint64_t transferred_ = 0;
    std::uint64_t total_ = 0;
    std::uint64_t filesDone_ = 0;
    std::uint64_t filesTotal_ = 0;
    std::uint64_t sourceCount_ = 1;
    QElapsedTimer clock_;
    std::function<qint64()> clockMs_;
    QVector<SpeedSample> samples_;
    bool haveLastObservation_ = false;
    std::uint64_t lastBytes_ = 0;
    qint64 lastMs_ = 0;
    std::uint64_t lastTotal_ = 0;
    qint64 lastLiveObservationMs_ = -1000000;
};

Fm::FileOperationDialog* createExplorerTransferDialog(Fm::FileOperation* operation);
