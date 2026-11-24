// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows 11 "Painel de detalhes" (Alt+Shift+P): a pane on the right of the file list that describes the selected item
// (preview or large icon, name, type and properties), the current folder when nothing is selected, or just the count when
// several items are selected. Geometry/colours/texts are the VM measurements of docs/fidelity/details-pane.md.
#ifndef PCMANFM_EXPLORERDETAILSPANE_H
#define PCMANFM_EXPLORERDETAILSPANE_H

#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/gioptrs.h>

#include <QDateTime>
#include <QIcon>
#include <QImage>
#include <QList>
#include <QLocale>
#include <QPointer>
#include <QString>
#include <QWidget>

class QAbstractItemModel;
class QItemSelectionModel;
class QScrollArea;
class QThreadPool;
class QToolBar;

namespace PCManFM {

class ExplorerComputerPage;
class TabPage;

namespace ExplorerDetails {

// Logical px at 100 % (the VM measured physical px at DPR 1).
inline constexpr int kGripWidth = 3;          // separator hit area (the 1 px line is its centre)
inline constexpr int kMinWidth = 302;         // grip + 299: the Windows minimum, also its width when first opened
inline constexpr int kMinListWidth = 205;     // the file list never gets narrower than this (Windows stops the drag there)
inline constexpr int kHeroHeight = 220;
// An SVG is parsed whole by QtSvg to learn its size: a bigger file (or any .svgz, which can inflate a thousand-fold) gets no "Dimensões" row.
inline constexpr qint64 kMaxSvgBytesForDimensions = 1024 * 1024;

// THE size formatter of the details pane AND of the Este Computador page (explorerComputerSizeText calls it):
// "0 bytes", "1 bytes", "394 bytes", "1023 bytes", "2,37 KB", "46,2 KB", "430 KB", "1,00 MB", "1,46 GB": 3 significant digits, truncated,
// decimal separator of the locale, no digit grouping, the Windows unit names (KB/MB/GB/TB for 1024 powers, the unit changes at 1024).
// Measured on the VM: 1 / 1023 bytes, 1,00 KB (1024), 1,00 MB (1 MiB), 1,46 GB. NOT MEASURED: 1000..1023 KB (rolls over at 1024 like the rest).
QString formatSize(qulonglong bytes, const QLocale& locale);
// "Espaço usado": whole percent, rounded UP. The VM showed 84 % for a disk whose KB-truncated texts (62,8 GB / 10,3 GB) bound the real use to
// 83,44..83,63 %: only rounding up gives 84 over that whole interval (nearest would give 83 for part of it, truncating always 83).
// One data point: it cannot tell "up" from "nearest" for values the VM did not show. 0 for an unknown total.
int usedPercent(qulonglong total, qulonglong freeBytes);
// "23/11/2026 21:16" (pt-BR: dd/MM/yyyy HH:mm, no seconds); other locales use their short date + time.
QString formatDate(const QDateTime& when, const QLocale& locale);

struct Row {
    QString label;
    QString value;
    bool operator==(const Row&) const = default;
};

struct Content {
    enum class Kind { Location, Multiple, Folder, File, Drive };
    Kind kind = Kind::Location;
    QString title;                 // "Subpasta", "2 itens selecionados", "pasta (9 itens)"
    QIcon icon;                    // hero icon / title icon of a file (null for Multiple: drawn)
    QString imagePath;             // local image whose preview fills the hero (empty: icon)
    qint64 imageMtime = 0;         // identity of the picture (path + mtime + size): a rewritten file refreshes its preview, a repeated refresh does not
    quint64 imageSize = 0;
    bool titleIcon = false;        // small icon left of the title (files only, as in Windows)
    bool share = false;            // "Compartilhar" button (files)
    bool properties = false;       // "Propriedades" button (everything that has rows)
    QString info;                  // the information box of Location/Multiple
    QList<Row> rows;
    bool operator==(const Content& o) const {
        return kind == o.kind && title == o.title && imagePath == o.imagePath && imageMtime == o.imageMtime && imageSize == o.imageSize &&
               titleIcon == o.titleIcon && share == o.share &&
               properties == o.properties && info == o.info && rows == o.rows;
    }
};

// What the pane shows. `folder` is the current folder, `itemCount` its visible items, `selection` the selected items.
Content describe(const Fm::FileInfoList& selection, const Fm::FilePath& folder, int itemCount, const QLocale& locale);
// Several items selected: only the count matters (the pane never needs the FileInfo list of a big selection).
Content describeMany(int count);
// The Este Computador page keeps its own selection (tiles, not a libfm model): nothing selected -> the location with its tile count,
// one tile -> the drive rows (Tipo, Espaço usado/livre, Tamanho total, Sistema de arquivos), several -> the count.
Content describeComputerPage(const ExplorerComputerPage& page, const QLocale& locale);
// "image/png" etc. dimensions without decoding the picture; invalid size when unreadable/not local or when the file is an SVG too big to parse
// (kMaxSvgBytesForDimensions). Blocking I/O: the pane runs it on dimensionsPool(), never on the GUI thread.
QSize imageDimensions(const QString& path);
// One-thread pools of the pane: the hero preview must not queue behind the folder view's hundreds of thumbnails (libfm's own single-thread
// pool), and the image header reads must not stall the GUI (slow mounts).
QThreadPool* previewPool();
QThreadPool* dimensionsPool();
// QSS gives a QToolBar one padding value for its four layout margins (8 px: the command buttons sat 8 px below the top and 2 px above
// the bottom line). The Windows bar puts them 6 px below the top, 4 px above the bottom line and 12 px from the right edge (item 12).
// Pins the layout margins to (8, 6, 12, 5 = 4 + the 1 px border row) and re-applies them after a style change.
void pinCommandBarMargins(QToolBar* bar);
// Window-level default locale of the app strings (pt-BR unless the system asks for another locale).
QLocale paneLocale();

}  // namespace ExplorerDetails

class ExplorerDetailsPane : public QWidget {
    Q_OBJECT
public:
    explicit ExplorerDetailsPane(QWidget* parent = nullptr);
    ~ExplorerDetailsPane() override;

    // Follows the selection and the model of this tab (null: nothing to show). Cheap to call again.
    void setPage(TabPage* page);
    // Recomputes the content now (the model/selection signals call it through a 0 ms timer).
    void refresh();
    const ExplorerDetails::Content& content() const { return content_; }
    // Counters of the work done (tests): refreshes run, hero thumbnail jobs started/cancelled, image header reads started.
    quint64 refreshCount() const { return refreshCount_; }
    quint64 previewJobsStarted() const { return previewStarted_; }
    quint64 previewJobsCancelled() const { return previewCancelled_; }
    quint64 dimensionJobsStarted() const { return dimensionsStarted_; }
    // Texts painted, in order (tests).
    QStringList paintedTexts() const;

    int paneWidth() const { return paneWidth_; }
    // The width the user wants (a drag, or the saved one): paneWidth() is that value limited by the window, and follows the window both ways.
    int desiredPaneWidth() const { return desiredWidth_; }
    void setPaneWidth(int width);                 // a user/explicit change: clamped to [kMinWidth, maximumPaneWidth()], emits paneWidthChanged
    // The saved width at start-up: remembered whole (the window is not at its final size yet), never reported back through paneWidthChanged.
    void restorePaneWidth(int width);
    int maximumPaneWidth() const;
    void setPaneVisible(bool visible);

Q_SIGNALS:
    void paneVisibleChanged(bool visible);
    void paneWidthChanged(int width);             // end of a drag / programmatic change
    void propertiesRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    friend class DetailsBody;
    struct ImageKey {
        QString path; qint64 mtime = 0; quint64 size = 0;
        bool isNull() const { return path.isEmpty(); }
        bool operator==(const ImageKey&) const = default;
    };
    static ImageKey keyOf(const ExplorerDetails::Content& c) { return {c.imagePath, c.imageMtime, c.imageSize}; }
    void connectPage(TabPage* page);
    void scheduleRefresh();
    void clampToWindow();
    void relayoutBody();
    int selectionCount() const;
    bool touchesSelection(const QModelIndex& topLeft, const QModelIndex& bottomRight) const;
    void startPreview(const ImageKey& key, const Fm::FileInfoList& file);
    void cancelPreview();
    void startDimensions(const ImageKey& key);
    void addDimensionsRow(ExplorerDetails::Content& content) const;
    void onDimensions(const ImageKey& key, const QSize& size);

    QPointer<TabPage> page_;
    QPointer<ExplorerComputerPage> computer_;   // the page's own selection/status when the tab shows Este Computador
    QPointer<QAbstractItemModel> model_;
    QPointer<QItemSelectionModel> selection_;
    class DetailsBody* body_ = nullptr;
    class DetailsGrip* grip_ = nullptr;
    QScrollArea* scroll_ = nullptr;
    ExplorerDetails::Content content_;
    QImage preview_;
    ImageKey previewKey_;          // the picture preview_ belongs to (its path may stay on screen while a newer version loads)
    ImageKey pendingKey_;          // the picture whose thumbnail job is running (or failed): the same picture never starts a second job
    Fm::GCancellablePtr previewCancel_;   // of the running job; cancelled when the selection moves on, the pane hides or dies
    ImageKey dimsKey_, dimsPendingKey_;
    QSize dims_;
    int paneWidth_ = ExplorerDetails::kMinWidth;
    int desiredWidth_ = ExplorerDetails::kMinWidth;
    bool refreshQueued_ = false;
    quint64 previewSerial_ = 0;
    quint64 refreshCount_ = 0, previewStarted_ = 0, previewCancelled_ = 0, dimensionsStarted_ = 0;
};

}  // namespace PCManFM

#endif
