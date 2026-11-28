// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerattrdialog.h"
#include "explorerframeddialog.h"
#include "explorersafetext.h"
#include "explorertextfit.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QToolTip>
#include <QVBoxLayout>

namespace PCManFM {
namespace ExplorerProps {

namespace {

// One line of a path that is deliberately elided in the middle (the tooltip carries the whole text; the text-fit audit reads that as declared).
class ElidedLine final : public QLabel, public TextFitProvider {
public:
    explicit ElidedLine(QWidget* parent) : QLabel(parent) {
        setTextFormat(Qt::PlainText);
        setMinimumWidth(10);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }
    void setValue(const QString& value) {
        const QString text = explorerSafeText(value);
        if(text == this->text()) return;
        setText(text);
        setToolTip(text);
        update();
    }
    QSize sizeHint() const override { return {10, int(std::ceil(QFontMetricsF(font(), this).height()))}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
    QString elided() const {
        const QFontMetricsF fm(font(), this);
        const qreal room = contentsRect().width();
        QString shown = fm.elidedText(text(), Qt::ElideMiddle, room);
        for(qreal ask = room - 1; ask > 0 && fm.horizontalAdvance(shown) > room; ask -= 1) shown = fm.elidedText(text(), Qt::ElideMiddle, ask);
        return shown;
    }
    QList<TextFitCell> textFitCells() const override {
        const QString shown = elided();
        return {{shown, QRectF(contentsRect()), false, shown != text() ? text() : QString()}};
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        style()->drawItemText(&p, contentsRect(), int(alignment()), palette(), isEnabled(), elided(), foregroundRole());
    }
    // The tooltip carries the whole path, which is a FILE NAME: Qt shows a tooltip that looks like HTML ("<b>x</b>") as rich text. The text stays
    // in toolTip() unchanged (the text-fit audit compares it with the full text); what is shown is the escaped plain text.
    bool event(QEvent* e) override {
        if(e->type() == QEvent::ToolTip && !toolTip().isEmpty()) {
            const auto* he = static_cast<QHelpEvent*>(e);
            QToolTip::showText(he->globalPos(), Qt::convertFromPlainText(toolTip(), Qt::WhiteSpaceNormal), this, rect());
            return true;
        }
        return QLabel::event(e);
    }
};

// pt is the source language: a plural is two strings (both marked for lupdate at the call site), never %n.
QString plural(qulonglong n, const QString& one, const QString& many) { return (n == 1 ? one : many).arg(n); }

class AttrBox final : public ExplorerFramedDialog {
    Q_OBJECT
public:
    AttrBox(QWidget* owner, bool readOnly) :
        ExplorerFramedDialog(owner, QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Aplicando atributos"), ExplorerFramedDialog::classicTheme()), readOnly_(readOnly) {
        setObjectName(QStringLiteral("explorerAttrProgress"));
        setFont(QApplication::font());
        // The box owns its look: the application's `QWidget { color }` sheet reaches a child window and wins over a palette.
        followApp(QStringLiteral(
            "QDialog#explorerAttrProgress QLabel { color:#1b1b1b; background:transparent; }"
            "QDialog#explorerAttrProgress QPlainTextEdit { background:#fdfdfd; color:#1b1b1b; border:1px solid #d0d0d0; selection-background-color:#0078d4; selection-color:#ffffff; }"
            "QDialog#explorerAttrProgress QProgressBar { background:#e6e6e6; border:1px solid #bcbcbc; border-radius:3px; min-height:14px; max-height:14px; }"
            "QDialog#explorerAttrProgress QProgressBar::chunk { background:#0067c0; border-radius:2px; }"
            "QDialog#explorerAttrProgress QPushButton { background:#fdfdfd; color:#1b1b1b; border:1px solid #d0d0d0; border-radius:3px; margin:1px; padding:0 12px; min-width:75px; min-height:23px; }"
            "QDialog#explorerAttrProgress QPushButton:default { border-color:#0078d4; }"
            "QDialog#explorerAttrProgress QPushButton:hover { background:#e5f1fb; border-color:#0078d4; }"
            "QDialog#explorerAttrProgress QPushButton:pressed { background:#cce4f7; border-color:#005499; }"
            "QDialog#explorerAttrProgress QPushButton:disabled { background:#f0f0f0; color:#6a6a6a; border-color:#d9d9d9; }"),
            QStringLiteral("QPushButton { margin:1px; padding:0 12px; min-width:75px; min-height:23px; } QProgressBar { min-height:14px; max-height:14px; }"));
        auto* lay = new QVBoxLayout(client());
        lay->setContentsMargins(12, 10, 12, 12);
        lay->setSpacing(8);
        status_ = label("attrProgStatus", QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Contando os itens…"));
        bar_ = new QProgressBar(client());
        bar_->setObjectName(QStringLiteral("attrProgBar"));
        bar_->setTextVisible(false);
        bar_->setRange(0, 0);
        count_ = label("attrProgCount", QString());
        current_ = new ElidedLine(client());
        current_->setObjectName(QStringLiteral("attrProgCurrent"));
        note_ = label("attrProgNote", QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Se você cancelar, o que já foi alterado continua alterado: as alterações não são desfeitas."));
        summary_ = label("attrReportSummary", QString());
        details_ = label("attrReportDetails", QString());
        declared_ = label("attrReportPartial", QString());
        list_ = new QPlainTextEdit(client());
        list_->setObjectName(QStringLiteral("attrReportList"));
        list_->setReadOnly(true);
        list_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        list_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        const int line = int(std::ceil(QFontMetricsF(font(), this).height()));
        list_->setMinimumHeight(6 * line + 10);
        cancel_ = new QPushButton(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Cancelar"), client());
        cancel_->setObjectName(QStringLiteral("attrProgCancel"));
        ok_ = new QPushButton(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "OK"), client());
        ok_->setObjectName(QStringLiteral("attrReportOk"));
        auto* row = new QHBoxLayout;
        row->addStretch(1);
        row->addWidget(cancel_);
        row->addWidget(ok_);
        for(QWidget* w : {static_cast<QWidget*>(status_), static_cast<QWidget*>(bar_), static_cast<QWidget*>(count_), static_cast<QWidget*>(current_),
                          static_cast<QWidget*>(note_), static_cast<QWidget*>(summary_), static_cast<QWidget*>(details_), static_cast<QWidget*>(declared_),
                          static_cast<QWidget*>(list_)})
            lay->addWidget(w);
        lay->addLayout(row);
        connect(cancel_, &QPushButton::clicked, this, [this] { requestCancel(); });
        connect(ok_, &QPushButton::clicked, this, &QDialog::accept);
        cancel_->setDefault(false);
        cancel_->setAutoDefault(false);
        setMode(Mode::Progress);
    }

    bool running() const { return mode_ == Mode::Progress; }

    void setProgress(const AttrProgress& p) {
        if(mode_ != Mode::Progress) return;
        if(p.counting) {
            bar_->setRange(0, 0);
            count_->setText(plural(p.done, QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 item encontrado"), QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 itens encontrados")));
        } else {
            const qulonglong total = qMax(p.total, p.done);   // the count is a first pass: the tree may have grown meanwhile
            bar_->setRange(0, int(qMin<qulonglong>(total, 1000000)));
            bar_->setValue(total > 1000000 ? int(p.done * 1000000 / total) : int(p.done));
            count_->setText(total == 1 ? QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "1 de 1 item") : QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 de %2 itens").arg(p.done).arg(total));
        }
        if(!canceling_) status_->setText(p.counting ? QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Contando os itens…")
                                                   : (readOnly_ ? QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Definindo como somente leitura…")
                                                                : QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Removendo a definição somente leitura…")));
        static_cast<ElidedLine*>(current_)->setValue(p.current);
    }

    void showReport(const AttrReport& r) {
        mode_ = Mode::Report;
        QString title;
        if(r.canceled) title = QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Operação cancelada");
        else if(r.failed) title = QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Atributos aplicados com falhas");
        else title = QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Atributos aplicados");
        chrome()->setTitle(title);
        setWindowTitle(title);
        summary_->setText(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1, %2")
                              .arg(plural(r.changed, QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 item alterado"), QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 itens alterados")), plural(r.failed, QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 falha"), QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 falhas"))));
        QStringList details;
        if(r.unchanged) details << plural(r.unchanged, QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 item já estava com esse atributo."), QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 itens já estavam com esse atributo."));
        if(r.links) details << plural(r.links, QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 link simbólico foi deixado como está (links nunca são seguidos)."), QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 links simbólicos foram deixados como estão (links nunca são seguidos)."));
        if(r.notEntered)
            details << plural(r.notEntered, QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 pasta não foi percorrida (outro ponto de montagem ou profundidade acima de %2 níveis)."),
                              QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "%1 pastas não foram percorridas (outro ponto de montagem ou profundidade acima de %2 níveis).")).arg(kAttrMaxDepth);
        details_->setText(details.join(QLatin1Char('\n')));
        details_->setVisible(!details.isEmpty());
        if(r.canceled)
            declared_->setText(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "A operação foi cancelada. Os itens já processados continuam alterados; as alterações não são desfeitas."));
        else if(r.failed)
            declared_->setText(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Alguns itens não puderam ser alterados. Os demais continuam alterados; as alterações não são desfeitas."));
        QStringList lines;
        const auto addEntries = [&](const QString& head, const QList<AttrEntry>& entries, qulonglong total) {
            if(entries.isEmpty()) return;
            lines << head;
            for(const AttrEntry& e : entries) lines << QStringLiteral("  %1 — %2").arg(explorerSafeText(e.path), explorerSafeText(e.reason));
            if(total > qulonglong(entries.size()))
                lines << QStringLiteral("  ") + plural(total - entries.size(), QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "… e mais %1 que não está listado."), QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "… e mais %1 que não estão listados."));
            lines << QString();
        };
        addEntries(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Falhas:"), r.failures, r.failed);
        addEntries(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Pastas não percorridas:"), r.skipped, r.notEntered);
        while(!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
        list_->setPlainText(lines.join(QLatin1Char('\n')));
        setMode(Mode::Report);
        ok_->setFocus();
    }

    // The standalone report (the owner went away): no parent, not modal.
    void showAsWindow() {
        setWindowModality(Qt::NonModal);
        show();
        raise();
    }

Q_SIGNALS:
    void cancelRequested();
    void dismissed();

public:
    void reject() override {
        if(running()) { requestCancel(); return; }   // Esc / the X while it runs = Cancelar; the report closes
        ExplorerFramedDialog::reject();
    }
    void done(int r) override {
        ExplorerFramedDialog::done(r);
        if(!notified_) { notified_ = true; Q_EMIT dismissed(); }
    }

private:
    enum class Mode { Progress, Report };

    QLabel* label(const char* name, const QString& text) {
        auto* l = new QLabel(text, client());
        l->setObjectName(QString::fromLatin1(name));
        l->setWordWrap(true);
        l->setTextFormat(Qt::PlainText);
        return l;
    }

    void requestCancel() {
        if(canceling_) return;
        canceling_ = true;
        cancel_->setEnabled(false);
        status_->setText(QCoreApplication::translate("PCManFM::ExplorerProps::AttrDialog", "Cancelando…"));
        Q_EMIT cancelRequested();
    }

    void setMode(Mode m) {
        mode_ = m;
        const bool progress = m == Mode::Progress;
        for(QWidget* w : {static_cast<QWidget*>(status_), static_cast<QWidget*>(bar_), static_cast<QWidget*>(count_), static_cast<QWidget*>(current_),
                          static_cast<QWidget*>(note_), static_cast<QWidget*>(cancel_)})
            w->setVisible(progress);
        for(QWidget* w : {static_cast<QWidget*>(summary_), static_cast<QWidget*>(declared_), static_cast<QWidget*>(ok_)}) w->setVisible(!progress);
        details_->setVisible(!progress && !details_->text().isEmpty());
        declared_->setVisible(!progress && !declared_->text().isEmpty());
        list_->setVisible(!progress && !list_->toPlainText().isEmpty());
        ok_->setDefault(!progress);
        ok_->setAutoDefault(!progress);
        const double k = qMax(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0);
        fitToLayout(qRound((progress ? 440 : 500) * k));
        if(isVisible()) recenter();
    }

    // The box changed size when it turned into the report: keep it centred where it was.
    void recenter() {
        const QPoint center = frameGeometry().center();
        const QSize outer = outerSize();
        resize(outer);
        move(center - QPoint(outer.width() / 2, outer.height() / 2));
    }

    bool readOnly_;
    Mode mode_ = Mode::Progress;
    bool canceling_ = false, notified_ = false;
    QLabel *status_ = nullptr, *count_ = nullptr, *note_ = nullptr, *summary_ = nullptr, *details_ = nullptr, *declared_ = nullptr;
    QLabel* current_ = nullptr;
    QProgressBar* bar_ = nullptr;
    QPlainTextEdit* list_ = nullptr;
    QPushButton *cancel_ = nullptr, *ok_ = nullptr;
};

}   // namespace

AttributeRun* AttributeRun::start(QWidget* owner, const AttrRequest& request) {
    qRegisterMetaType<PCManFM::ExplorerProps::AttrReport>();
    return new AttributeRun(request, owner);
}

AttributeRun::AttributeRun(const AttrRequest& request, QWidget* owner) : QObject(qApp), readOnly_(request.readOnly) {
    job_ = new AttributeJob(request, this);
    auto* box = new AttrBox(owner ? owner->window() : nullptr, request.readOnly);
    box_ = box;
    if(owner) box->setWindowModality(Qt::WindowModal);
    connect(job_, &AttributeJob::progress, box, &AttrBox::setProgress);   // queued: the worker never touches the box
    connect(box, &AttrBox::cancelRequested, job_, &AttributeJob::cancel);
    connect(box, &QObject::destroyed, job_, &AttributeJob::cancel);       // the owner (and with it the box) was closed: stop, report on our own
    connect(box, &AttrBox::dismissed, this, &AttributeRun::dismissed);
    connect(job_, &QThread::finished, this, &AttributeRun::onJobFinished);
    job_->start();
    box->show();
}

AttributeRun::~AttributeRun() {
    if(job_) {
        job_->cancel();
        job_->wait();
    }
}

bool AttributeRun::running() const { return job_ && job_->isRunning(); }

void AttributeRun::onJobFinished() {
    report_ = job_->report();
    reported_ = true;
    auto* box = qobject_cast<AttrBox*>(box_.data());
    if(!box) {   // the owner is gone: the partial state must still be declared
        box = new AttrBox(nullptr, readOnly_);
        box_ = box;
        connect(box, &AttrBox::dismissed, this, &AttributeRun::dismissed);
        box->showReport(report_);
        box->showAsWindow();
        return;
    }
    box->showReport(report_);
}

void AttributeRun::dismissed() {
    if(done_ || !reported_) return;
    done_ = true;
    if(box_) box_->deleteLater();
    Q_EMIT finished(report_);
    deleteLater();
}

}   // namespace ExplorerProps
}   // namespace PCManFM

#include "explorerattrdialog.moc"
