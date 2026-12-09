// SPDX-License-Identifier: GPL-2.0-or-later
#include "exploreranimationpolicy.h"
#include "explorertransferdialog.h"
#include "explorerconflictdialog.h"
#include "explorerspeedgraph.h"
#include "explorertransfercontroller.h"
#include "explorertransferformat.h"
#include "explorersafetext.h"
#include "explorerfileprompts.h"
#include <fileoperation.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <algorithm>
#include <optional>
#include <cmath>
#include <dirent.h>
#include <gio/gio.h>
#include <sys/stat.h>
#include <string>
#include <memory>

// Geometry/colours measured from the Windows 11 copy dialog; see docs/fidelity/transfer-dialog-measurements.md (dark, phase 3)
// and docs/fidelity/transfer-dialog.md (light, running graph, texts, conflict). 96 DPI, device pixel ratio 1.
namespace {
constexpr int kWidth = 449;
constexpr int kCollapsedHeight = 165;
constexpr int kExpandedHeight = 287;
constexpr int kCollapsedSeparatorY = 120;
constexpr int kExpandedSeparatorY = 242;
constexpr int kContentX = 27;          // bar/graph outer left edge
constexpr int kContentWidth = 395;     // bar/graph outer width (with border)
constexpr int kBarY = 90;
constexpr int kBarHeight = 15;
// The live feed samples about once per second (the graph updates about every second). libfm calls setDataTransferred every 2nd tick of a
// 500 ms QTimer, which jitters: the gate sits well under 1 s so a 975 ms interval is not thrown away.
constexpr qint64 kLiveSampleIntervalMs = 800;

// Buttons are drawn by hand: keep them out of the QDialog default-button logic (Enter must not trigger them)
// and draw a focus indicator only for keyboard focus (Tab/Backtab/Shortcut), never at rest or after a click.
class FocusRingButton : public QPushButton {
public:
    FocusRingButton(const ExplorerDialogTheme* theme, QWidget* parent) : QPushButton(parent), theme_(theme) {
        setAutoDefault(false);
        setDefault(false);
        setFlat(true);
        setFocusPolicy(Qt::TabFocus);
        setCursor(Qt::ArrowCursor);   // observed: the pointer stays an arrow over the buttons and the footer row
    }
protected:
    bool keyboardFocus() const {
        return hasFocus() && (focusReason_ == Qt::TabFocusReason || focusReason_ == Qt::BacktabFocusReason ||
                              focusReason_ == Qt::ShortcutFocusReason);
    }
    void drawFocusRing(QPainter& p, const QRectF& r) const {
        if(!keyboardFocus()) return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(theme_->focusRing, 1));
        p.drawRect(r.adjusted(1, 1, -2, -2));
        p.restore();
    }
    void focusInEvent(QFocusEvent* e) override { focusReason_ = e->reason(); QPushButton::focusInEvent(e); update(); }
    void focusOutEvent(QFocusEvent* e) override { QPushButton::focusOutEvent(e); focusReason_ = Qt::OtherFocusReason; update(); }
    const ExplorerDialogTheme* theme_;
private:
    Qt::FocusReason focusReason_ = Qt::OtherFocusReason;
};

// Glyphs are drawn, not font characters: no Segoe/Windows font or shell asset is bundled (the MIT Fluent glyphs are credited in icons/fluent/NOTICE).
class GlyphButton final : public FocusRingButton {
public:
    GlyphButton(const QString& glyph, const ExplorerDialogTheme* theme, QWidget* parent) : FocusRingButton(theme, parent) {
        setProperty("glyph", glyph);
    }
    void setGlyph(const QString& glyph) { setProperty("glyph", glyph); update(); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if(isEnabled() && (underMouse() || isDown())) {
            p.setPen(Qt::NoPen);
            p.setBrush(isDown() ? theme_->pressed : theme_->hover);
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 4, 4);
        }
        const QColor colour = isEnabled() ? theme_->glyph : theme_->glyphDim;
        const QPointF c(width() / 2.0, height() / 2.0);
        const QString glyph = property("glyph").toString();
        p.setPen(Qt::NoPen);
        p.setBrush(colour);
        if(glyph == QLatin1String("pause")) {           // measured box 9x8
            p.drawRect(QRectF(c.x() - 4.5, c.y() - 4, 3, 8));
            p.drawRect(QRectF(c.x() + 1.5, c.y() - 4, 3, 8));
        } else if(glyph == QLatin1String("resume")) {   // measured box ~8x9
            QPainterPath tri;
            tri.moveTo(c.x() - 3.5, c.y() - 4.5);
            tri.lineTo(c.x() - 3.5, c.y() + 4.5);
            tri.lineTo(c.x() + 4.0, c.y());
            tri.closeSubpath();
            p.drawPath(tri);
        } else {                                        // cancel: 9x8 cross
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(colour, 1.1));
            p.drawLine(QPointF(c.x() - 4, c.y() - 4), QPointF(c.x() + 4, c.y() + 4));
            p.drawLine(QPointF(c.x() - 4, c.y() + 4), QPointF(c.x() + 4, c.y() - 4));
        }
        drawFocusRing(p, QRectF(rect()));
    }
};

// Footer row "⌄ Mais detalhes": chevron at x 32..40 and text at x 52 (dialog coordinates).
class FooterButton final : public FocusRingButton {
public:
    explicit FooterButton(const ExplorerDialogTheme* theme, QWidget* parent) : FocusRingButton(theme, parent) {}
    bool expanded = false;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if(underMouse() || isDown()) p.fillRect(rect().adjusted(2, 2, -2, -2), isDown() ? theme_->pressed : theme_->hover);
        const double cy = height() / 2.0;
        p.setPen(QPen(theme_->glyph, 1.1));
        p.setBrush(Qt::NoBrush);
        QPainterPath chevron;
        if(expanded) { chevron.moveTo(31, cy + 2); chevron.lineTo(35.5, cy - 2); chevron.lineTo(40, cy + 2); }
        else         { chevron.moveTo(31, cy - 2); chevron.lineTo(35.5, cy + 2); chevron.lineTo(40, cy - 2); }
        p.drawPath(chevron);
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.drawText(QRectF(51, 0, width() - 51, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
        drawFocusRing(p, QRectF(rect()));
    }
};

// File names are attacker-controlled: control, line-break and bidi/format characters become U+FFFD (explorersafetext.h).
QString safeName(const QString& name) { return PCManFM::explorerSafeText(name); }

// Qt treats ToolTip text as rich text whenever it looks like HTML (QLabel::setTextFormat does not apply to it),
// so a tooltip carrying a file name must be escaped explicitly.
QString plainToolTip(const QString& text) {
    return QStringLiteral("<span>") + text.toHtmlEscaped() + QStringLiteral("</span>");
}

QString persistedPath() {
    const QString forced = qEnvironmentVariable("EXPLORER_TRANSFER_DIALOG_CONF");
    if(!forced.isEmpty()) return forced;
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/transfer-dialog.conf");
}

// Transfer windows open right now (for the cascade of simultaneous ones).
QList<QPointer<ExplorerTransferDialog>>& openDialogs() {
    static QList<QPointer<ExplorerTransferDialog>> list;
    return list;
}
}  // namespace

ExplorerTransferDialog::ExplorerTransferDialog(Fm::FileOperation* operation)
    : Fm::FileOperationDialog(operation), content_(new QWidget(this)),
      summary_(new QLabel(content_)), progressText_(new QLabel(content_)),
      detailName_(new ExplorerElidedLabel(content_)), detailRemaining_(new QLabel(content_)), detailItems_(new QLabel(content_)),
      progress_(new QProgressBar(content_)), separator_(new QWidget(content_)), graph_(new ExplorerSpeedGraph(content_)),
      detailsButton_(nullptr), pauseButton_(nullptr), cancelButton_(nullptr),
      operation_(operation), backendJob_(operation->job()) {
    clock_.start();
    chrome_ = new ExplorerDialogChrome(this, kWidth, kCollapsedHeight);
    dark_ = ExplorerDialogTheme::paletteIsDark();
    detailsButton_ = new FooterButton(&chrome_->theme(), content_);
    pauseButton_ = new GlyphButton(QStringLiteral("pause"), &chrome_->theme(), content_);
    cancelButton_ = new GlyphButton(QStringLiteral("cancel"), &chrome_->theme(), content_);
    openDialogs().append(this);
    // Match the verb to the actual operation; don't label moves/deletes as copies.
    switch(operation->type()) {
    case Fm::FileOperation::Copy: verb_ = tr("Copiando"); break;
    case Fm::FileOperation::Move: verb_ = tr("Movendo"); break;
    case Fm::FileOperation::Link: verb_ = tr("Criando links para"); break;
    // Measured on the VM: "Reciclando 20.000 itens de bin1" / "Excluindo 20.000 itens de perm1", the graph counts items per second.
    case Fm::FileOperation::Trash: verb_ = tr("Reciclando"); showsDestination_ = false; itemsMode_ = true; break;
    case Fm::FileOperation::Delete: verb_ = tr("Excluindo"); showsDestination_ = false; itemsMode_ = true; break;
    case Fm::FileOperation::UnTrash: verb_ = tr("Restaurando"); showsDestination_ = false; break;
    case Fm::FileOperation::ChangeAttr: verb_ = tr("Alterando atributos de"); showsDestination_ = false; break;
    }
    graph_->setItemsMode(itemsMode_);
    // Retain libfm-qt's original widgets and their private state: merely hide
    // its presentation. Base error/conflict methods remain fully functional.
    for(QWidget* child : findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
        if(child != content_ && !qobject_cast<ExplorerDialogChrome*>(child) && !child->objectName().startsWith(QLatin1String("transfer"))) child->hide();
    if(layout()) {
        // The base dialog's own (now hidden) layout must not manage or squash content_:
        // its spacers/nested layouts gave content_ height 0 in the collapsed state.
        layout()->setContentsMargins(0, 0, 0, 0);
        layout()->setSpacing(0);
        layout()->setEnabled(false);
    }
    content_->setObjectName(QStringLiteral("transferContent"));
    summary_->setObjectName(QStringLiteral("transferSummary"));
    summary_->setTextFormat(Qt::RichText);
    summary_->setText(tr("Descobrindo itens"));
    progressText_->setObjectName(QStringLiteral("transferPercent"));
    progressText_->setTextFormat(Qt::PlainText);
    progressText_->setText(tr("0% concluído"));
    for(QLabel* l : {detailName_, detailRemaining_, detailItems_}) {
        l->setTextFormat(Qt::PlainText);   // file names are untrusted: never interpreted as rich text
        l->hide();
    }
    detailName_->setObjectName(QStringLiteral("transferDetailName"));
    detailRemaining_->setObjectName(QStringLiteral("transferDetailRemaining"));
    detailItems_->setObjectName(QStringLiteral("transferDetailItems"));
    progress_->setObjectName(QStringLiteral("transferProgress"));
    progress_->setRange(0, 100);
    progress_->setValue(0);
    progress_->setTextVisible(false);
    separator_->setObjectName(QStringLiteral("transferSeparator"));
    separator_->setAttribute(Qt::WA_StyledBackground, true);
    graph_->setObjectName(QStringLiteral("transferSpeedGraph"));
    graph_->hide();
    detailsButton_->setObjectName(QStringLiteral("transferDetailsButton"));
    detailsButton_->setText(tr("Mais detalhes"));
    pauseButton_->setObjectName(QStringLiteral("pauseButton"));
    pauseButton_->setAccessibleName(tr("Pausar"));
    pauseButton_->setToolTip(tr("Pausar a operação"));
    pauseButton_->hide();
    cancelButton_->setObjectName(QStringLiteral("transferCancelButton"));
    cancelButton_->setAccessibleName(tr("Cancelar"));
    cancelButton_->setToolTip(tr("Cancelar"));
    connect(chrome_, &ExplorerDialogChrome::closeRequested, this, &ExplorerTransferDialog::reject);

    expanded_ = false;
    updateDetailTexts();
    applyTheme();
    updatePresentation();
    relayout();
    updateTitle();
    connect(detailsButton_, &QPushButton::clicked, this, &ExplorerTransferDialog::toggleDetails);
    connect(pauseButton_, &QPushButton::clicked, this, &ExplorerTransferDialog::togglePause);
    connect(cancelButton_, &QPushButton::clicked, this, &ExplorerTransferDialog::reject);
    if(rememberedDetailsExpanded()) setDetailsExpanded(true, false);
    if(operation && operation->isRunning() && operation->job()) {
        controller_ = new ExplorerTransferController(operation->job(), this);
        if(controller_->attachLate() && controller_->supportsPause()) {
            setPauseAvailable(true);
            connect(controller_, &ExplorerTransferController::telemetryUpdated,
                    this, &ExplorerTransferDialog::refreshPauseState);
            refreshPauseState();
        } else {
            delete controller_;
            controller_ = nullptr;
        }
    }
}

ExplorerTransferDialog::~ExplorerTransferDialog() {
    openDialogs().removeAll(QPointer<ExplorerTransferDialog>(this));
}

namespace { int g_extraShowDelayMs = ExplorerTransferDialog::kExtraShowDelayMs; }
void ExplorerTransferDialog::setExtraShowDelayMs(int ms) { g_extraShowDelayMs = std::max(0, ms); }

void ExplorerTransferDialog::setVisible(bool visible) {
    if(!visible) {
        if(showTimer_) showTimer_->stop();
        Fm::FileOperationDialog::setVisible(false);
        return;
    }
    if(itemsMode_ && !shownOnce_ && g_extraShowDelayMs > 0 && !isVisible()) {
        if(!showTimer_) {
            showTimer_ = new QTimer(this);
            showTimer_->setSingleShot(true);
            connect(showTimer_, &QTimer::timeout, this, [this] { shownOnce_ = true; Fm::FileOperationDialog::setVisible(true); });
        }
        // a hide() in between stops the timer but keeps the object: every request to show that finds it idle starts the wait again
        if(!showTimer_->isActive()) showTimer_->start(g_extraShowDelayMs);
        return;                       // later: libfm destroys a window that was never shown when the operation ends first
    }
    shownOnce_ = true;
    if(showTimer_) showTimer_->stop();
    Fm::FileOperationDialog::setVisible(true);
}

void ExplorerTransferDialog::showNow() {
    shownOnce_ = true;
    if(showTimer_) showTimer_->stop();
    Fm::FileOperationDialog::setVisible(true);
}

ExplorerSpeedGraph* ExplorerTransferDialog::speedGraph() const { return graph_; }

bool ExplorerTransferDialog::rememberedDetailsExpanded() {
    return QSettings(persistedPath(), QSettings::IniFormat).value(QStringLiteral("DetailsExpanded"), false).toBool();
}

void ExplorerTransferDialog::forgetRememberedDetails() {
    const QString path = persistedPath();
    if(QFileInfo::exists(path)) QFile::remove(path);
}

void ExplorerTransferDialog::setDarkTheme(bool dark) {
    if(dark_ == dark) return;
    dark_ = dark;
    applyTheme();
}

void ExplorerTransferDialog::applyTheme() {
    const ExplorerDialogTheme t = ExplorerDialogTheme::of(dark_);
    chrome_->setTheme(t);
    graph_->setDark(dark_);
    content_->setStyleSheet(QStringLiteral("#transferContent{background:transparent;border:none;}"
                                           "#transferContent QLabel{background:transparent;color:%1;}")
                            .arg(t.text.name()));
    summary_->setStyleSheet(QStringLiteral("QLabel{font-size:12px;}"));
    progressText_->setStyleSheet(QStringLiteral("QLabel{font-size:14px;}"));
    for(QLabel* l : {detailName_, detailRemaining_, detailItems_}) l->setStyleSheet(QStringLiteral("QLabel{font-size:12px;}"));
    separator_->setStyleSheet(QStringLiteral("#transferSeparator{background:%1;}").arg(t.separator.name()));
    updatePresentation();
    if(prepared_) setPrepared();
    update();
}

void ExplorerTransferDialog::changeEvent(QEvent* e) {
    Fm::FileOperationDialog::changeEvent(e);
    if(e->type() == QEvent::ApplicationPaletteChange || e->type() == QEvent::PaletteChange) {
        const bool dark = ExplorerDialogTheme::paletteIsDark();
        if(dark != dark_) setDarkTheme(dark);
    }
}

void ExplorerTransferDialog::paintEvent(QPaintEvent*) {
    QPainter p(this);
    chrome_->paint(p);
}

void ExplorerTransferDialog::resizeEvent(QResizeEvent* e) {
    Fm::FileOperationDialog::resizeEvent(e);
    chrome_->onResize();
}

void ExplorerTransferDialog::showEvent(QShowEvent* e) {
    Fm::FileOperationDialog::showEvent(e);
    chrome_->onShow();
    if(!placed_) {
        placed_ = true;
        int index = 0;
        for(const auto& other : openDialogs()) {
            if(other == this) break;
            if(other && other->isVisible()) ++index;
        }
        if(!testAttribute(Qt::WA_Moved)) chrome_->placeInitially(index);
        // Opening: the window manager animates the mapping of a top-level window (Cinnamon: map effect on normal windows and dialogs), so the
        // app adds no fade of its own (docs/fidelity/animations.md: no double animation; with the WM effects off nothing moves).
        const bool still = !PCManFM::ExplorerAnimationPolicy::appAnimatesTopLevelWindows() || QGuiApplication::platformName() == QLatin1String("offscreen")
                           || qEnvironmentVariable("EXPLORER_TRANSFER_ANIMATION") == QLatin1String("0");
        if(!still) {
            setWindowOpacity(0.0);
            auto* fade = new QPropertyAnimation(this, "windowOpacity", this);
            fade->setDuration(120);
            fade->setStartValue(0.0);
            fade->setEndValue(1.0);
            fade->start(QAbstractAnimation::DeleteWhenStopped);
        }
    }
}

void ExplorerTransferDialog::relayout() {
    const int totalHeight = expanded_ ? kExpandedHeight : kCollapsedHeight;
    chrome_->setVisibleSize(kWidth, totalHeight);   // fixed size = frame + shadow margin
    const int m = chrome_->margin();
    content_->setGeometry(m, m, kWidth, totalHeight);   // height() is not yet updated for a never-shown dialog
    const int sepY = expanded_ ? kExpandedSeparatorY : kCollapsedSeparatorY;
    summary_->setGeometry(28, 43, 393, 18);
    progressText_->setGeometry(28, 62, 320, 20);
    pauseButton_->setGeometry(350, 57, 32, 31);   // centre (366, 72.5) in the measured window
    cancelButton_->setGeometry(397, 57, 32, 31);  // centre (413, 72.5)
    progress_->setGeometry(kContentX, kBarY, kContentWidth, kBarHeight);
    graph_->setGeometry(kContentX, kBarY, kContentWidth, ExplorerSpeedGraph::kHeight);
    detailName_->setGeometry(28, 181, 393, 16);
    detailRemaining_->setGeometry(28, 197, 393, 16);
    detailItems_->setGeometry(28, 213, 393, 16);
    separator_->setGeometry(3, sepY, kWidth - 6, 1);
    detailsButton_->setGeometry(1, sepY + 1, kWidth - 2, totalHeight - sepY - 3);
    for(QWidget* b : {findChild<QWidget*>(QStringLiteral("transferMinimize")), findChild<QWidget*>(QStringLiteral("transferMaximize")),
                      findChild<QWidget*>(QStringLiteral("transferClose"))})
        if(b) b->raise();
}

void ExplorerTransferDialog::setPauseAvailable(bool available) {
    pauseAvailable_ = available;
    pauseButton_->setVisible(available);
    if(available) applyTransferState(ExplorerTransferController::State::Running, false);
}

bool ExplorerTransferDialog::detailsExpanded() const { return expanded_; }

void ExplorerTransferDialog::setDetailsExpanded(bool expanded, bool remember) {
    if(remember) {
        QSettings s(persistedPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("DetailsExpanded"), expanded);
    }
    if(expanded_ == expanded) return;
    expanded_ = expanded;
    progress_->setVisible(!expanded_);
    graph_->setVisible(expanded_);
    for(QLabel* l : {detailName_, detailRemaining_, detailItems_}) l->setVisible(expanded_);
    detailsButton_->setText(expanded_ ? tr("Menos detalhes") : tr("Mais detalhes"));
    static_cast<FooterButton*>(detailsButton_)->expanded = expanded_;
    relayout();
    detailsButton_->update();
}

QString ExplorerTransferDialog::conflictFolderName(const Fm::FileInfo& file) {
    // a trashed item's folder is trash:/// (named "/"): it is "Lixeira" (QA2 T2, "Arquivos de /")
    if(file.path().hasUriScheme("trash")) return QCoreApplication::translate("PCManFM::ExplorerNav", "Lixeira");
    return file.dirPath().isValid() ? QString::fromUtf8(file.dirPath().baseName().get()) : QString();
}

void ExplorerTransferDialog::setSourceFiles(const Fm::FilePathList& files) {
    sourcePaths_ = files;
    sourceCount_ = std::max<std::size_t>(files.size(), 1);
    if(!files.empty() && files.front().hasUriScheme("trash")) {
        // Debug 6 (QA2 T2): restoring from the Recycle Bin read "Restaurando 1 item: trash:" (the folder of "trash:///x" is "trash:")
        sourceName_ = safeName(QCoreApplication::translate("PCManFM::ExplorerNav", "Lixeira"));
    }
    else if(!files.empty()) {
        const QString path = QString::fromUtf8(files.front().toString().get());
        sourceName_ = QFileInfo(QFileInfo(path).absolutePath()).fileName();
        if(sourceName_.isEmpty()) sourceName_ = QFileInfo(path).fileName();
        sourceName_ = safeName(sourceName_);
    }
    if(itemsMode_ && !prepared_ && !sourceName_.isEmpty()) {   // "Preparando-se para reciclar de bin1" until the items are known
        const QString what = verb_ == tr("Reciclando") ? tr("reciclar") : tr("excluir");
        summary_->setText(tr("Preparando-se para %1 de %2").arg(what, sourceName_.toHtmlEscaped()));
    }
    updateTitle();
    setCurFile(currentFileName_);
}
void ExplorerTransferDialog::setDestPath(const Fm::FilePath& destination) {
    destinationPath_ = destination;
    const QString path = QString::fromUtf8(destination.toString().get());
    destinationName_ = QFileInfo(path).fileName();
    if(destinationName_.isEmpty()) destinationName_ = path;
    destinationName_ = safeName(destinationName_);
}

QString ExplorerTransferDialog::summaryHtml() const {
    const QString count = ExplorerTransferFormat::items(filesTotal_ ? filesTotal_ : sourceCount_);
    const QString link = QStringLiteral("<a href=\"#\" style=\"color:%2;text-decoration:none\">%1</a>");
    const QString color = chrome_->theme().link.name();
    // Review E: elide the NAMES (not the HTML) to the 393 px label width, then escape; tooltip keeps the full text.
    QFont f = summary_->font();
    f.setPixelSize(12);
    const QFontMetrics fm(f);
    constexpr int kSummaryWidth = 393 - 8;   // a label of 393 px; rich text measures a little wider than the plain text (w29: 394.4 px for 393)
    const bool both = showsDestination_ && !sourceName_.isEmpty() && !destinationName_.isEmpty();
    // A language whose sentence is longer than the label even without the names (w29: Spanish "Enviando a la Papelera de reciclaje 1.234.567.890.123
    // elementos de ..."): the names cannot be elided any further, so the whole plain sentence is elided to the label width (the tooltip keeps all of it).
    const auto plainElided = [&](const QString& frame, const QString& full, int names = 1) -> QString {
        if(fm.horizontalAdvance(frame) + names * 40 <= kSummaryWidth) return QString();   // 40 px: the least room a name is given below
        return fm.elidedText(full, Qt::ElideRight, kSummaryWidth, Qt::TextSingleLine).toHtmlEscaped();
    };
    if(both) {
        const QString frame = tr("%1 %2 de %3 para %4").arg(verb_, count, QString(), QString());
        if(const QString plain = plainElided(frame, tr("%1 %2 de %3 para %4").arg(verb_, count, sourceName_, destinationName_), 2); !plain.isEmpty()) return plain;
        const int room = std::max(40, (kSummaryWidth - fm.horizontalAdvance(frame)) / 2);
        const QString src = fm.elidedText(sourceName_, Qt::ElideMiddle, room, Qt::TextSingleLine);
        const QString dst = fm.elidedText(destinationName_, Qt::ElideMiddle, room, Qt::TextSingleLine);
        return tr("%1 %2 de %3 para %4").arg(verb_, count, link.arg(src.toHtmlEscaped(), color), link.arg(dst.toHtmlEscaped(), color));
    }
    if(itemsMode_ && !sourceName_.isEmpty()) {
        const QString frame = tr("%1 %2 de %3").arg(verb_, count, QString());
        if(const QString plain = plainElided(frame, tr("%1 %2 de %3").arg(verb_, count, sourceName_)); !plain.isEmpty()) return plain;
        const QString src = fm.elidedText(sourceName_, Qt::ElideMiddle, std::max(40, kSummaryWidth - fm.horizontalAdvance(frame)), Qt::TextSingleLine);
        return tr("%1 %2 de %3").arg(verb_, count, link.arg(src.toHtmlEscaped(), color));
    }
    if(!sourceName_.isEmpty()) {
        const QString frame = tr("%1 %2: %3").arg(verb_, count, QString());
        if(const QString plain = plainElided(frame, tr("%1 %2: %3").arg(verb_, count, sourceName_)); !plain.isEmpty()) return plain;
        const QString src = fm.elidedText(sourceName_, Qt::ElideMiddle, std::max(40, kSummaryWidth - fm.horizontalAdvance(frame)), Qt::TextSingleLine);
        return tr("%1 %2: %3").arg(verb_, count, src.toHtmlEscaped());
    }
    const QString bare = tr("%1 %2").arg(verb_, count);
    return fm.horizontalAdvance(bare) > kSummaryWidth ? fm.elidedText(bare, Qt::ElideRight, kSummaryWidth, Qt::TextSingleLine).toHtmlEscaped() : bare;
}

void ExplorerTransferDialog::setPrepared() {
    prepared_ = true;
    summary_->setText(summaryHtml());
    const bool both = showsDestination_ && !sourceName_.isEmpty() && !destinationName_.isEmpty();
    const QString count = ExplorerTransferFormat::items(filesTotal_ ? filesTotal_ : sourceCount_);
    if(both) summary_->setToolTip(plainToolTip(tr("%1 %2 de %3 para %4").arg(verb_, count, sourceName_, destinationName_)));
    else if(itemsMode_ && !sourceName_.isEmpty()) summary_->setToolTip(plainToolTip(tr("%1 %2 de %3").arg(verb_, count, sourceName_)));
    else if(!sourceName_.isEmpty()) summary_->setToolTip(plainToolTip(tr("%1 %2: %3").arg(verb_, count, sourceName_)));
}
void ExplorerTransferDialog::setCurFile(QString file) {
    currentFileName_ = QFileInfo(file).fileName();
    if(currentFileName_.isEmpty()) currentFileName_ = file;
    currentFileName_ = safeName(currentFileName_);
    updateDetailTexts();
}
void ExplorerTransferDialog::setPercent(unsigned int percent) {
    percent_ = qMin(percent, 100u);
    progress_->setValue(static_cast<int>(percent_));
    updateTitle();
    updatePresentation();
}
void ExplorerTransferDialog::setDataTransferred(std::uint64_t finished, std::uint64_t total) {
    // libfm reports whole finished files only, while its percentage already includes the file in flight (a single large file
    // would sit at 0 bytes until it ends). The percentage is floor(ratio*100), so it never overstates: use the larger of the two.
    if(total > 0 && percent_ > 0) finished = std::max<std::uint64_t>(finished, std::uint64_t(double(total) * percent_ / 100.0));
    transferred_ = finished; total_ = total;
    const qint64 now = clockMs_ ? clockMs_() : clock_.elapsed();
    if(itemsMode_ && backendJob_) {   // delete: the graph counts ITEMS per second (read-only counters of the running job)
        std::uint64_t totalSize = 0, totalCount = 0, doneSize = 0, doneCount = 0;
        backendJob_->totalAmount(totalSize, totalCount);
        backendJob_->finishedAmount(doneSize, doneCount);
        filesDone_ = doneCount; filesTotal_ = totalCount;
        feedItems(doneCount, totalCount, now);
        updateDetailTexts();
        return;
    }
    // Live feed: one observation per second (the graph updates about every second on Windows). The first call, and any call
    // after the counters restarted, only sets the baseline.
    if(now - lastLiveObservationMs_ >= kLiveSampleIntervalMs || !haveLastObservation_) {
        lastLiveObservationMs_ = now;
        recordSpeedSample(finished, total, now);
    }
    updateDetailTexts();
}
void ExplorerTransferDialog::feedItems(std::uint64_t done, std::uint64_t total, qint64 now) {
    if(now - lastLiveObservationMs_ >= kLiveSampleIntervalMs || !haveLastObservation_) {
        lastLiveObservationMs_ = now;
        recordSpeedSample(done, total, now);
    }
}

void ExplorerTransferDialog::setFilesProcessed(std::uint64_t finished, std::uint64_t total) {
    filesDone_ = finished; filesTotal_ = total;
    if(itemsMode_) feedItems(finished, total, clockMs_ ? clockMs_() : clock_.elapsed());   // recycle: only counts are reported
    if(itemsMode_ && backendJob_ && operation_ && operation_->type() == Fm::FileOperation::Delete) {
        // "Itens restantes: 27.017 (26,3 KB)" (measured): the delete job knows the bytes too (the trash job counts items in both numbers: no size there)
        std::uint64_t totalSize = 0, totalCount = 0, doneSize = 0, doneCount = 0;
        backendJob_->totalAmount(totalSize, totalCount);
        backendJob_->finishedAmount(doneSize, doneCount);
        if(totalSize > 0) { total_ = totalSize; transferred_ = std::min(doneSize, totalSize); }
    }
    setPrepared();
    updateDetailTexts();
}
void ExplorerTransferDialog::setRemainingTime(unsigned int seconds) {
    // Only libfm's own estimate is shown; until it has one the row says "Calculando…".
    // After the first estimate libfm reports 0 when under a second is left: that is "almost done" (the measured Windows row stays at
    // "Cerca de 5 segundos" to the end), not a fresh "Calculando…".
    if(seconds > 0) haveEstimate_ = true;
    else if(haveEstimate_) seconds = 5;
    remainingSeconds_ = seconds;
    updateDetailTexts();
}

bool ExplorerTransferDialog::recordSpeedSample(std::uint64_t bytes, std::uint64_t total, qint64 atMs) {
    const auto rebase = [&] { haveLastObservation_ = true; lastBytes_ = bytes; lastMs_ = atMs; lastTotal_ = total; };
    if(total == 0) return false;
    if(!haveLastObservation_) {             // a rate needs an interval
        rebase();
        return false;
    }
    if(total != lastTotal_) {               // the x scale changed: the old series cannot be mixed in
        const bool hadSamples = !samples_.isEmpty();
        samples_.clear();
        rebase();
        samplesDirty_ = true;
        if(hadSamples) updatePresentation();
        return false;
    }
    if(atMs <= lastMs_) return false;
    if(bytes < lastBytes_) {                // counter went backwards: restart from here
        rebase();
        return false;
    }
    if(bytes == lastBytes_) return false;   // stalled: the clock stays, so the next rate averages over the stall
    SpeedSample sample;
    sample.intervalSeconds = double(atMs - lastMs_) / 1000.0;
    sample.bytesPerSecond = double(bytes - lastBytes_) / sample.intervalSeconds;
    sample.fraction = std::min(1.0, double(bytes) / double(total));
    rebase();
    if(!samples_.isEmpty() && sample.fraction < samples_.last().fraction) return false;   // keep x monotonic
    samples_.append(sample);
    samplesDirty_ = true;
    // Bounded: merge adjacent pairs (bytes and time conserved, x of the later one) when the vector is full.
    constexpr int kMaxSamples = 512;
    if(samples_.size() > kMaxSamples) {
        QVector<SpeedSample> merged;
        merged.reserve(samples_.size() / 2 + 1);
        int i = 0;
        for(; i + 1 < samples_.size(); i += 2) {
            const SpeedSample& x = samples_[i];
            const SpeedSample& y = samples_[i + 1];
            SpeedSample m;
            m.intervalSeconds = x.intervalSeconds + y.intervalSeconds;
            m.bytesPerSecond = m.intervalSeconds > 0
                ? (x.bytesPerSecond * x.intervalSeconds + y.bytesPerSecond * y.intervalSeconds) / m.intervalSeconds : 0;
            m.fraction = y.fraction;
            merged.append(m);
        }
        if(i < samples_.size()) merged.append(samples_[i]);
        samples_ = merged;
    }
    updatePresentation();
    return true;
}

QVector<ExplorerTransferDialog::SpeedSample> ExplorerTransferDialog::speedSamples() const { return samples_; }

void ExplorerTransferDialog::updateDetailTexts() {
    // Long names are elided to the measured label width (393 px, geometry unchanged); the tooltip keeps the full text.
    const QString fullName = tr("Nome: %1").arg(currentFileName_);
    detailName_->setText(detailName_->fontMetrics().elidedText(fullName, Qt::ElideMiddle, 393, Qt::TextSingleLine));
    detailName_->setToolTip(plainToolTip(fullName));
    // Observed: while cancelling the row is left empty after its caption.
    detailRemaining_->setText(cancelRequested_ ? tr("Tempo restante:") : ExplorerTransferFormat::remainingLine(remainingSeconds_));
    const std::uint64_t items = filesTotal_ ? (filesTotal_ > filesDone_ ? filesTotal_ - filesDone_ : 0) : sourceCount_;
    if(total_)
        detailItems_->setText(tr("Itens restantes: %1 (%2)").arg(ExplorerTransferFormat::count(items),
            ExplorerTransferFormat::dataSize(total_ > transferred_ ? total_ - transferred_ : 0)));
    else
        detailItems_->setText(tr("Itens restantes: %1").arg(ExplorerTransferFormat::count(items)));
}

void ExplorerTransferDialog::updateTitle() {
    const QString base = tr("%1% concluído").arg(percent_);
    const QString text = cancelRequested_ ? tr("Cancelando - %1").arg(base)
                       : paused_ ? tr("Pausado - %1").arg(base)
                       : pausing_ ? tr("Pausando - %1").arg(base) : base;
    chrome_->setTitle(text);
    progressText_->setText(text);
}

void ExplorerTransferDialog::updatePresentation() {
    const ExplorerDialogTheme& t = chrome_->theme();
    const bool yellow = paused_ || cancelRequested_;
    const QColor accent = yellow ? t.barPaused : t.barFill;
    const QString barStyle = QStringLiteral("QProgressBar{border:1px solid %1;background:%2;}"
                                            "QProgressBar::chunk{background:%3;margin:0;}")
                             .arg(t.barBorder.name(), t.barTrack.name(), accent.name());
    if(barStyle != barStyle_) { barStyle_ = barStyle; progress_->setStyleSheet(barStyle); }   // re-polishing only when the colours change
    // The graph keeps the running colours while cancelling (observed) and turns yellow only when paused.
    graph_->setState(paused_ ? ExplorerSpeedGraph::State::Paused
                  : cancelRequested_ ? ExplorerSpeedGraph::State::Cancelling : ExplorerSpeedGraph::State::Running);
    graph_->setProgress(percent_ / 100.0);
    if(samplesDirty_) {   // the controller refreshes ~10 times a second, the series changes about once a second
        samplesDirty_ = false;
        QVector<ExplorerSpeedGraph::Sample> model;
        model.reserve(samples_.size());
        for(const SpeedSample& s : samples_) model.append({s.fraction, s.bytesPerSecond, s.intervalSeconds});
        graph_->setSamples(model);
    }
}

void ExplorerTransferDialog::applyTransferState(ExplorerTransferController::State state, bool pauseAcknowledged) {
    using State = ExplorerTransferController::State;
    const bool wasPaused = paused_;
    if(state == State::Cancelling) cancelRequested_ = true;
    // Paused only after a real backend ACK; Cancelling keeps the last known pause state.
    if(state == State::Paused || (state == State::Pausing && pauseAcknowledged)) paused_ = true;
    else if(state == State::Running || state == State::Preparing || state == State::Pausing) paused_ = false;
    pausing_ = state == State::Pausing && !pauseAcknowledged && !cancelRequested_;
    if(wasPaused && !paused_) haveLastObservation_ = false;   // Retomar: the pause must not be averaged into a rate
    auto* pause = static_cast<GlyphButton*>(pauseButton_);
    if(cancelRequested_) {
        pause->setGlyph(paused_ ? QStringLiteral("resume") : QStringLiteral("pause"));
        pause->setEnabled(false);
        cancelButton_->setEnabled(false);
    } else if(state == State::Pausing && !pauseAcknowledged) {
        // Keep the UI honest: no Resume until the backend acknowledges the pause.
        pause->setGlyph(QStringLiteral("pause"));
        pause->setEnabled(false);
        pause->setAccessibleName(tr("Pausando…"));
        pause->setToolTip(tr("Pausando…"));
    } else if(paused_) {
        pause->setGlyph(QStringLiteral("resume"));
        pause->setEnabled(true);
        pause->setAccessibleName(tr("Retomar"));
        pause->setToolTip(tr("Retomar a operação"));
    } else if(state == State::Running || state == State::Preparing) {
        pause->setGlyph(QStringLiteral("pause"));
        pause->setEnabled(true);
        pause->setAccessibleName(tr("Pausar"));
        pause->setToolTip(tr("Pausar a operação"));
    } else {
        pause->setEnabled(false);
    }
    updateDetailTexts();
    updateTitle();
    updatePresentation();
}

void ExplorerTransferDialog::reject() {
    // Windows shows "Cancelando" until the job really ends and libfm's base reject() would hide at once, so
    // "Cancelando" is entered only once the backend ACCEPTED the cancellation. FileOperation::onJobFinish()
    // destroys the dialog when the job truly ends. Esc and the window ✕ end up here too, without confirmation
    // (QDialog behaviour inherited here; not observed on Windows).
    using State = ExplorerTransferController::State;
    abandonTooLarge();                              // Cancel / Esc / the X / Alt+F4: whatever the user said Yes to for the Recycle Bin is dropped, whatever the backend answers
    if(cancelRequested_) return;                    // one backend request only
    QPointer<ExplorerTransferDialog> self(this);
    bool accepted = false;
    bool closable = false;                          // nothing left to cancel: let the user leave
    if(controller_) {
        accepted = controller_->cancel();
        if(!self) return;
        const State state = controller_->snapshot().state;
        const bool active = state == State::Preparing || state == State::Running || state == State::Pausing ||
                            state == State::Paused || state == State::Cancelling;
        closable = !accepted && !active;            // not accepted but still active: transient race, stays usable
    } else if(backendJob_) {
        accepted = backendJob_->requestCancellation();
        if(!self) return;
        closable = !accepted;
    } else {
        closable = true;                            // no controller and no live job: base (closing) behaviour
    }
    if(accepted)
        applyTransferState(State::Cancelling, false);
    else if(closable)
        QDialog::reject();                          // hides only; the FileOperation still destroys the dialog
}

void ExplorerTransferDialog::toggleDetails() { setDetailsExpanded(!expanded_, true); }

void ExplorerTransferDialog::togglePause() {
    if(!controller_) return;
    using State = ExplorerTransferController::State;
    const auto snapshot = controller_->snapshot();
    // ▶ is shown from the real backend ACK, which can precede the controller's own Pausing->Paused tick:
    // what the button shows must be what the click does (paused_ is set only from an ACKed state).
    const bool acknowledgedPause = snapshot.state == State::Paused ||
                                   (snapshot.state == State::Pausing && (snapshot.paused || paused_));
    if(acknowledgedPause)
        controller_->resume();
    else if(snapshot.state == State::Running)
        controller_->pause();
    refreshPauseState();
}

void ExplorerTransferDialog::refreshPauseState() {
    if(!controller_) return;
    const auto snapshot = controller_->snapshot();
    applyTransferState(snapshot.state, snapshot.paused);
}

// ---- conflicts and errors (Windows pages instead of the upstream rename / message boxes) -----------------------------------------

namespace {
// Files below `src` (or `src` itself) whose same-named counterpart already exists below `dst`: directories present on both sides are
// merged, so only their contents can collide. Raw bytes (names need not be UTF-8); lstat, so symlinks are neither followed nor descended.
// The walk runs on the GUI thread while the job waits for the answer, so what it costs is bounded by what it READS, not by what it
// finds: every entry is counted before any lstat (a huge source against a destination that has none of its names reads just as much),
// and a time budget stops it whatever the entry limit says.
struct CollisionWalk {
    int maxVisited;          // <= 0: no entry limit
    qint64 budgetMs;         // <= 0: no time limit
    QElapsedTimer clock;
    int visited = 0;
    int collisions = 0;
    bool truncated = false;  // an entry was left unread: `collisions` is a lower bound
    CollisionWalk(int maxEntries, int budget) : maxVisited(maxEntries), budgetMs(budget) { clock.start(); }
    // To be called for each entry read, before anything is asked of the file system about it.
    bool take() {
        if(truncated) return false;
        if((maxVisited > 0 && visited >= maxVisited) || (budgetMs > 0 && clock.hasExpired(budgetMs))) {
            truncated = true;
            return false;
        }
        ++visited;
        return true;
    }
};

void walkCollisions(const std::string& src, const std::string& dst, int depth, CollisionWalk& walk) {
    if(!walk.take()) return;
    struct stat ds;
    if(::lstat(dst.c_str(), &ds) != 0) return;
    struct stat ss;
    if(depth < 64 && ::lstat(src.c_str(), &ss) == 0 && S_ISDIR(ss.st_mode) && S_ISDIR(ds.st_mode)) {
        if(DIR* d = ::opendir(src.c_str())) {
            while(const dirent* e = ::readdir(d)) {
                const std::string name = e->d_name;
                if(name == "." || name == "..") continue;
                walkCollisions(src + "/" + name, dst + "/" + name, depth + 1, walk);
                if(walk.truncated) break;   // stop reading the directory too, not only counting
            }
            ::closedir(d);
        }
        return;
    }
    ++walk.collisions;
}

// What the dialog shows is a decision about whatever sits under the cursor: a Qt dialog it parents can outlive neither it nor a
// minimised window, so the page is run through this and released here (even if the parent died in the nested event loop).
ExplorerConflictDialog::Result runPage(QPointer<ExplorerTransferDialog> owner, ExplorerConflictDialog* raw) {
    QPointer<ExplorerConflictDialog> page(raw);
    if(owner && owner->isMinimized()) owner->showNormal();   // a minimised parent can hide its transient page and leave the job waiting
    raw->run();   // exec(), or the test script's answer
    if(!page) return ExplorerConflictDialog::Result::Cancel;
    const ExplorerConflictDialog::Result r = page->result();
    delete page.data();
    return r;
}
// "a//b/" and "a/b" are one place. Bytes, never QString: a name that is not UTF-8 must not be altered on the way (QDir::cleanPath works on text).
QByteArray cleanBytes(const QByteArray& path) {
    QByteArray out;
    out.reserve(path.size());
    for(const char c : path) {
        if(c == '/' && !out.isEmpty() && out.back() == '/') continue;
        out.append(c);
    }
    while(out.size() > 1 && out.back() == '/') out.chop(1);
    return out;
}
QByteArray keyBytesOf(const Fm::FilePath& path) {
    if(!path.isValid()) return QByteArray();
    return path.isNative() ? cleanBytes(QByteArray(path.localPath().get())) : QByteArray(path.toString().get());
}
}  // namespace

ExplorerTransferDialog::CollisionCount ExplorerTransferDialog::countCollisions(const QByteArrayList& sourcePaths, const QByteArray& destinationDir, int maxVisited, int budgetMs) {
    CollisionWalk walk(maxVisited, budgetMs);
    for(const QByteArray& source : sourcePaths) {
        const int slash = source.lastIndexOf('/');
        const QByteArray name = slash >= 0 ? source.mid(slash + 1) : source;
        if(name.isEmpty()) continue;
        walkCollisions(source.toStdString(), QByteArray(destinationDir + '/' + name).toStdString(), 0, walk);
        if(walk.truncated) break;
    }
    return {walk.collisions, walk.visited, walk.truncated};
}

QString ExplorerTransferDialog::conflictKey(const QByteArray& source, const QByteArray& destination) {
    return QString::fromLatin1(cleanBytes(source) + '\0' + cleanBytes(destination));   // Latin-1 maps byte <-> char one to one
}

// Top-level sources that are regular files and already exist as regular files in the (native) destination: the files whose conflict the
// engine will ask about, in the order it asks. Directories merge (the engine asks about the files inside them one by one).
// Raw bytes, like the engine (a name that is not UTF-8 is a file all the same), and bounded like the count: every source read takes one
// entry of the budget BEFORE anything is asked of the file system, and past the limit the list stops (the engine asks about the rest one by one).
QVector<ExplorerConflictDialog::ConflictItem> ExplorerTransferDialog::collectCollisions(bool* truncated) const {
    QVector<ExplorerConflictDialog::ConflictItem> out;
    if(truncated) *truncated = false;
    if(!destinationPath_.isValid() || !destinationPath_.isNative()) return out;
    const QByteArray dir = cleanBytes(QByteArray(destinationPath_.localPath().get()));
    const auto lastName = [](const QByteArray& path) {
        const int slash = path.lastIndexOf('/');
        return slash >= 0 ? path.mid(slash + 1) : path;
    };
    const QString dstFolder = safeName(QString::fromUtf8(lastName(dir).isEmpty() ? dir : lastName(dir)));
    CollisionWalk walk(collisionMaxVisited_, collisionBudgetMs_);
    for(const auto& source : sourcePaths_) {
        if(!source.isNative()) continue;
        const QByteArray from = cleanBytes(QByteArray(source.localPath().get()));
        const QByteArray name = lastName(from);
        if(name.isEmpty()) continue;
        if(!walk.take()) { if(truncated) *truncated = true; break; }
        const QByteArray to = cleanBytes(dir + '/' + name);
        if(to == from) continue;   // pasting into its own folder: the engine has its own page for that
        struct stat fs, ts;
        if(::stat(from.constData(), &fs) != 0 || S_ISDIR(fs.st_mode)) continue;
        if(::stat(to.constData(), &ts) != 0 || S_ISDIR(ts.st_mode)) continue;
        const int slash = from.lastIndexOf('/');
        const QByteArray parent = slash > 0 ? from.left(slash) : QByteArray("/");
        ExplorerConflictDialog::ConflictItem item;
        item.key = conflictKey(from, to);
        item.source.name = safeName(QString::fromUtf8(name));
        item.source.folder = safeName(QString::fromUtf8(lastName(parent)));
        item.source.size = quint64(fs.st_size);
        item.source.modified = QDateTime::fromSecsSinceEpoch(qint64(fs.st_mtim.tv_sec));
        item.dest.name = item.source.name;
        item.dest.folder = dstFolder;
        item.dest.size = quint64(ts.st_size);
        item.dest.modified = QDateTime::fromSecsSinceEpoch(qint64(ts.st_mtim.tv_sec));
        out << item;
    }
    return out;
}

ExplorerTransferDialog::NameCollisions ExplorerTransferDialog::countNameCollisions() const {
    // The sources that already exist in the (native) destination, folders merged: what Windows announces as "N arquivos com os
    // mesmos nomes". "Substituir todos" also overwrites the files inside colliding folders, so those are counted too.
    if(!destinationPath_.isValid() || !destinationPath_.isNative()) return {};
    const QByteArray dir = QByteArray(destinationPath_.localPath().get());
    QByteArrayList natives;
    int n = 0;
    for(const auto& source : sourcePaths_) {
        if(source.isNative()) { natives << QByteArray(source.localPath().get()); continue; }
        struct stat st;
        const QByteArray name = QByteArray(source.baseName().get());
        if(!name.isEmpty() && ::lstat(QByteArray(dir + '/' + name).constData(), &st) == 0) ++n;
    }
    const CollisionCount walked = countCollisions(natives, dir, collisionMaxVisited_, collisionBudgetMs_);
    return {std::max(n + walked.collisions, 1), walked.truncated};
}

Fm::FilePath ExplorerTransferDialog::keepBothTarget(const Fm::FilePath& existing, bool directory) {
    // "Manter ambos": the first free "name (N).ext" beside the existing file. The name is the REAL one (bytes of the path), never the
    // display name, which is altered for names that are not valid UTF-8; existence is asked of the file system the path lives on
    // (a remote destination is checked too, not assumed free).
    const QByteArray name(existing.baseName().get());
    const Fm::FilePath dir = existing.parent();
    Fm::FilePath trial;
    for(int n = 2; n < 10000; ++n) {
        trial = dir.child(ExplorerConflictDialog::numberedNameBytes(name, n, directory).constData());
        bool taken;
        if(trial.isNative()) {
            struct stat st;
            taken = ::lstat(trial.localPath().get(), &st) == 0;
        } else {
            taken = g_file_query_exists(trial.gfile().get(), nullptr);
        }
        if(!taken) break;
    }
    return trial;
}

// The engine's answer for one conflict: the user's decision for THAT file (Replace / Skip / keep both with the next free numbered name).
Fm::FileOperationJob::FileExistsAction ExplorerTransferDialog::engineAction(int decision, const Fm::FileInfo& dest, Fm::FilePath& newDest) const {
    using Job = Fm::FileOperationJob;
    using R = ExplorerConflictDialog::Result;
    switch(static_cast<R>(decision)) {
    case R::Replace: return Job::OVERWRITE;
    case R::Skip: return Job::SKIP;
    case R::KeepBoth:
        newDest = keepBothTarget(dest.path(), dest.isDir());
        return Job::RENAME;
    default: return Job::CANCEL;   // closing the window, Esc, Cancel: the whole operation stops and nothing is overwritten
    }
}

Fm::FileOperationJob::FileExistsAction ExplorerTransferDialog::askRename(const Fm::FileInfo& src, const Fm::FileInfo& dest, Fm::FilePath& newDest) {
    using Job = Fm::FileOperationJob;
    using R = ExplorerConflictDialog::Result;
    using Outcome = ExplorerConflictDialog::ListOutcome;
    showNow();     // a page of this window is about to open: the window itself is no longer waiting for its delay
    // Same file on both sides (paste into the own folder): the upstream rename dialog handles that case.
    if(src.path() == dest.path()) return Fm::FileOperationDialog::askRename(src, dest, newDest);
    if(conflictDefault_ != Job::CANCEL) return conflictDefault_;
    // A decision already taken for this file in the comparison list ("Deixe-me decidir para cada arquivo").
    // The key is (source, destination): two sources with the same name colliding with one destination are two questions, each with its own
    // answer (keyed by destination alone, the last answer would have been given to both and a "Ignorar" lost to a later "Substituir").
    const QByteArray destBytes = keyBytesOf(dest.path());
    const QString destKey = conflictKey(keyBytesOf(src.path()), destBytes);
    const auto planned = [&]() -> std::optional<Job::FileExistsAction> {
        const auto it = planned_.find(destKey);
        if(it == planned_.end()) return std::nullopt;
        R decision = it.value();
        planned_.erase(it);   // asked once; if the engine ever asks again, the user is asked
        // Never overwrite what an earlier planned Replace of ANOTHER source has just written to the same destination: that would destroy
        // the first file (a move would also remove it from its folder). The repeated one is left alone, the safest answer.
        if(decision == R::Replace) {
            if(replacedDestinations_.contains(destBytes)) decision = R::Skip;
            else replacedDestinations_.insert(destBytes);
        }
        return engineAction(int(decision), dest, newDest);
    };
    if(const auto answer = planned()) return *answer;
    const auto facts = [](const Fm::FileInfo& f) {
        ExplorerConflictDialog::FileFacts x;
        x.name = safeName(f.displayName());
        x.folder = safeName(conflictFolderName(f));
        x.size = f.size();
        x.modified = QDateTime::fromSecsSinceEpoch(qint64(f.mtime()));
        return x;
    };
    const QString html = summaryHtml();
    const auto one = [&]() {   // the file asked about, as a one-row list
        ExplorerConflictDialog::ConflictItem item;
        item.key = destKey;
        item.source = facts(src);
        item.dest = facts(dest);
        return item;
    };
    QPointer<ExplorerTransferDialog> self(this);
    // The comparison list is a modal page like the others: a minimised progress window is restored first, and if the window dies inside
    // the page (decideEach() watches its own dialog) the answer is CANCEL and nothing of `this` is touched again.
    const auto runList = [&](const QVector<ExplorerConflictDialog::ConflictItem>& items, QVector<ExplorerConflictDialog::Decision>* out) {
        if(isMinimized()) showNormal();
        const Outcome o = ExplorerConflictDialog::decideEach(items, out, this);
        return self ? o : Outcome::Cancel;
    };
    R choice = R::DecideEach;
    if(!conflictAsked_) {
        conflictAsked_ = true;
        const NameCollisions found = countNameCollisions();
        bool listCut = false;
        const QVector<ExplorerConflictDialog::ConflictItem> all = collectCollisions(&listCut);
        const int count = std::max(found.count, int(all.size()));
        const bool atLeast = found.atLeast || listCut;
        if(count >= 2) {
            for(;;) {
                choice = runPage(self, ExplorerConflictDialog::multiple(html, count, this, atLeast));
                if(!self) return Job::CANCEL;
                if(choice == R::Replace) { conflictDefault_ = Job::OVERWRITE; return Job::OVERWRITE; }
                if(choice == R::Skip) { conflictDefault_ = Job::SKIP; return Job::SKIP; }
                if(choice != R::DecideEach) return Job::CANCEL;   // close button / Esc / anything unexpected: stop, never overwrite
                // "Deixe-me decidir para cada arquivo": ONE list with every colliding file; the engine's questions are answered from it.
                QVector<ExplorerConflictDialog::ConflictItem> items = all;
                bool hasCurrent = false;
                for(const auto& it : items) hasCurrent = hasCurrent || it.key == destKey;
                if(!hasCurrent) items.prepend(one());   // the file being asked about is always part of the list
                QVector<ExplorerConflictDialog::Decision> decided;
                const Outcome outcome = runList(items, &decided);
                if(!self) return Job::CANCEL;
                if(outcome == Outcome::Back) continue;
                if(outcome != Outcome::Continue) return Job::CANCEL;
                for(const auto& d : decided) planned_.insert(d.key, d.result);
                decideEach_ = true;
                if(const auto answer = planned()) return *answer;
                return Job::CANCEL;   // unreachable: the current file is always in the list
            }
        }
    }
    // One file: the three-choice page (or, after "decidir" on the many-files page, the comparison list directly). Esc on the list always goes
    // back to the three-choice page of THIS file (it never cancels the whole operation by accident); nothing is overwritten by going back.
    bool direct = decideEach_;
    for(;;) {
        if(direct) choice = R::DecideEach;
        else {
            choice = runPage(self, ExplorerConflictDialog::single(html, facts(src), facts(dest), this));
            if(!self) return Job::CANCEL;
            if(choice != R::DecideEach) return engineAction(int(choice), dest, newDest);
        }
        QVector<ExplorerConflictDialog::Decision> decided;
        const Outcome outcome = runList({one()}, &decided);
        if(!self) return Job::CANCEL;
        if(outcome == Outcome::Back) { direct = false; continue; }
        if(outcome != Outcome::Continue || decided.isEmpty()) return Job::CANCEL;
        return engineAction(int(decided.first().result), dest, newDest);
    }
}

Fm::Job::ErrorAction ExplorerTransferDialog::error(GError* err, Fm::Job::ErrorSeverity severity) {
    using Sev = Fm::Job::ErrorSeverity;
    // Same policy as the upstream dialog: below MODERATE (what a size scan or an unreadable subfolder reports) nothing is asked and the
    // job goes on; MODERATE/SEVERE offer retry, skip this item or give up; CRITICAL has already cancelled the job (only OK).
    if(severity < Sev::MODERATE) return Fm::Job::ErrorAction::CONTINUE;
    showNow();     // an error page: the window comes with it
    const bool critical = severity == Sev::CRITICAL;
    // An item that does not fit in the Recycle Bin: Windows asks "Este arquivo é muito grande para a Lixeira. Deseja excluí-lo permanentemente?"
    // (measured, M-B). The overlay's trash job raises this only for errors other than NOT_SUPPORTED (that one it handles by itself, afterwards).
    // Nothing is deleted here: a Yes only notes the item, which is deleted (the box said so) once the trash operation has ended; No leaves it.
    if(!critical && operation_ && operation_->type() == Fm::FileOperation::Trash && PCManFM::ExplorerFilePrompts::isTooLargeForTrash(err)) {
        Fm::FilePath item = backendJob_ ? backendJob_->currentFile() : Fm::FilePath();
        if(!item.isValid() && sourcePaths_.size() == 1) item = sourcePaths_.front();    // the job names the item it is on; a lone source is the only candidate
        QPointer<ExplorerTransferDialog> alive(this);
        // the file the user is about to be asked about, as a file: deleted later only if it is still this one
        const PCManFM::ItemIdentity identity = item.isValid() ? PCManFM::ExplorerFilePrompts::identityOf(item) : PCManFM::ItemIdentity();
        const bool yes = item.isValid() && PCManFM::ExplorerFilePrompts::askTooLargeForTrash(item, this);
        if(yes && alive && !cancelRequested_) {
            if(!tooLarge_) {
                tooLarge_ = std::make_shared<PCManFM::DeferredDeletes>();
                PCManFM::ExplorerFilePrompts::deleteAfterOperation(operation_, tooLarge_, parentWidget());
            }
            tooLarge_->add(item, identity);
        }
        return Fm::Job::ErrorAction::CONTINUE;      // the trash job goes on with the next item; this one stays unless the user said Yes
    }
    const QString detail = err && err->message ? safeName(ExplorerTransferFormat::glibError(QString::fromUtf8(err->message), currentFileName_)) : QString();
    QString title = tr("Erro");
    QString message = detail.isEmpty() ? tr("A operação não pôde ser concluída.") : detail;
    if(err && err->domain == G_IO_ERROR && err->code == G_IO_ERROR_BUSY) {
        title = tr("Arquivo em Uso");
        message = tr("A ação não pode ser concluída porque o arquivo está aberto em outro programa.") + QStringLiteral("\n")
                  + tr("Feche o arquivo e tente novamente.");
    } else if(err && err->domain == G_IO_ERROR && err->code == G_IO_ERROR_PERMISSION_DENIED) {
        title = tr("Você precisa de permissão");
        message = tr("Você precisa de permissão para executar esta ação.") + QStringLiteral("\n") + detail;
    }
    using Choices = ExplorerConflictDialog::ErrorChoices;
    QPointer<ExplorerTransferDialog> self(this);
    const auto deferred = tooLarge_;      // kept apart: the answer may come when this window is already gone
    // "Tentar novamente" is offered only where the answer can be RETRY and a retry can succeed. NOT_SUPPORTED is the same on every attempt
    // (and the engine's own refusals of a directory into itself or of a special file do not look at the answer: there RETRY would be a
    // silent "Ignorar"). The engine does not say which of its other error points honour RETRY: see docs/fidelity/transfer-dialog.md §8.
    const bool retryCanHelp = !(err && err->domain == G_IO_ERROR && err->code == G_IO_ERROR_NOT_SUPPORTED);
    const Choices choices = critical ? Choices::OkOnly : retryCanHelp ? Choices::RetrySkipCancel : Choices::SkipCancel;
    const auto result = runPage(self, ExplorerConflictDialog::error(title, message, ExplorerConflictDialog::FileFacts(), this, choices));
    using R = ExplorerConflictDialog::Result;
    if(!critical && self) {
        if(result == R::Retry) return Fm::Job::ErrorAction::RETRY;
        if(result == R::Skip) return Fm::Job::ErrorAction::CONTINUE;
    }
    if(deferred) deferred->cancel();      // gave up the whole operation (or a critical error ended it): nothing noted for the Recycle Bin is deleted
    return Fm::Job::ErrorAction::ABORT;   // "Cancelar", X, Esc: the user gave up the whole operation (an explicit, labelled choice)
}

Fm::FileOperationDialog* createExplorerTransferDialog(Fm::FileOperation* operation) {
    return new ExplorerTransferDialog(operation);
}
