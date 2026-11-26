// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerspeedgraph.h"
#include "explorertransferformat.h"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QCoreApplication>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPolygonF>
#include <algorithm>
#include <cmath>

namespace {

// Colours read from the pixels of the Windows 11 copy dialog (VM, 100 %, 2026-11-25), RGB exactly as captured.
//  dark : background 44, border 87, ring 56; running fill #60CDFF, tint 60,92,107, grid 63,100,118 / 48,56,60;
//         paused fill #FCE100, tint 75,71,37, grid 89,83,34 / 60,58,40; line and label white.
//  light: background 255, border 188, ring 230; running fill 6,176,37, tint 166,229,144, grid 142,221,123 / 205,239,211;
//         paused fill 176,152,0, tint 241,233,151, grid 235,225,131 / 239,234,204; line and label black.
const ExplorerSpeedGraph::Colors kDark[2] = {
    {QColor(44, 44, 44), QColor(87, 87, 87), QColor(56, 56, 56), QColor(96, 205, 255), QColor(60, 92, 107),
     QColor(63, 100, 118), QColor(48, 56, 60), QColor(255, 255, 255), QColor(255, 255, 255)},
    {QColor(44, 44, 44), QColor(87, 87, 87), QColor(56, 56, 56), QColor(252, 225, 0), QColor(75, 71, 37),
     QColor(89, 83, 34), QColor(60, 58, 40), QColor(255, 255, 255), QColor(255, 255, 255)}};
const ExplorerSpeedGraph::Colors kLight[2] = {
    {QColor(255, 255, 255), QColor(188, 188, 188), QColor(230, 230, 230), QColor(6, 176, 37), QColor(166, 229, 144),
     QColor(142, 221, 123), QColor(205, 239, 211), QColor(0, 0, 0), QColor(0, 0, 0)},
    {QColor(255, 255, 255), QColor(188, 188, 188), QColor(230, 230, 230), QColor(176, 152, 0), QColor(241, 233, 151),
     QColor(235, 225, 131), QColor(239, 234, 204), QColor(0, 0, 0), QColor(0, 0, 0)}};

// Horizontal grid rows (graph-local, 96 dpi): between the two rings, 4 interior lines.
constexpr int kGridRows[4] = {17, 32, 48, 63};
// Vertical grid: 9 lines at 1 + 39.2 k (k = 1..9), the plot being 392 px wide between the rings.
constexpr double kGridStep = 39.2;
// The line may sit anywhere; the curve peak sits at half the plot height after a rescale.
constexpr double kRescaleAbove = 0.70;
constexpr double kPeakAfterRescale = 0.50;

class SpeedGraphAccessible final : public QAccessibleWidget {
public:
    explicit SpeedGraphAccessible(QWidget* w) : QAccessibleWidget(w, QAccessible::Graphic) {}
    QString text(QAccessible::Text t) const override {
        const auto* g = static_cast<const ExplorerSpeedGraph*>(widget());
        switch(t) {
        case QAccessible::Name: {
            const QString name = g->accessibleName();
            return name.isEmpty() ? QCoreApplication::translate("ExplorerSpeedGraph", "Gráfico de velocidade da transferência") : name;
        }
        case QAccessible::Value: {
            const QString text = g->speedText();
            if(!text.isEmpty()) return text;
            return g->state() == ExplorerSpeedGraph::State::Paused ? QCoreApplication::translate("ExplorerSpeedGraph", "Pausado") : QCoreApplication::translate("ExplorerSpeedGraph", "Velocidade: calculando…");
        }
        case QAccessible::Description: return g->accessibleDescription();
        default: return QAccessibleWidget::text(t);
        }
    }
};

QAccessibleInterface* graphFactory(const QString& className, QObject* object) {
    if(className == QLatin1String("ExplorerSpeedGraph") && object && object->isWidgetType())
        return new SpeedGraphAccessible(static_cast<QWidget*>(object));
    return nullptr;
}
}  // namespace

ExplorerSpeedGraph::Colors ExplorerSpeedGraph::colors(bool dark, State state) {
    const int i = state == State::Paused ? 1 : 0;
    return dark ? kDark[i] : kLight[i];
}

ExplorerSpeedGraph::ExplorerSpeedGraph(QWidget* parent) : QWidget(parent), ring_(kCapacity) {
    static const bool installed = (QAccessible::installFactory(&graphFactory), true);
    Q_UNUSED(installed);
    setFixedSize(kWidth, kHeight);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::NoFocus);
    setAccessibleName(QCoreApplication::translate("ExplorerSpeedGraph", "Gráfico de velocidade da transferência"));
}

void ExplorerSpeedGraph::setDark(bool dark) { if(dark_ != dark) { dark_ = dark; update(); } }

void ExplorerSpeedGraph::setState(State state) {
    if(state_ == state) return;
    state_ = state;
    update();
    notifyAccessibility();
}

void ExplorerSpeedGraph::setProgress(double fraction) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    if(qFuzzyCompare(progress_ + 1, fraction + 1)) return;
    progress_ = fraction;
    update();
}

void ExplorerSpeedGraph::pushRing(const Sample& s) {
    if(size_ == kCapacity) {
        // Full: merge adjacent pairs (bytes and time conserved, x of the later one) so the whole transfer still fits.
        QVector<Sample> merged;
        merged.reserve(kCapacity / 2 + 1);
        int i = 0;
        for(; i + 1 < size_; i += 2) {
            const Sample& a = ring_[(head_ + i) % kCapacity];
            const Sample& b = ring_[(head_ + i + 1) % kCapacity];
            Sample m;
            m.intervalSeconds = a.intervalSeconds + b.intervalSeconds;
            m.bytesPerSecond = m.intervalSeconds > 0
                ? (a.bytesPerSecond * a.intervalSeconds + b.bytesPerSecond * b.intervalSeconds) / m.intervalSeconds : 0;
            m.fraction = b.fraction;
            merged.append(m);
        }
        if(i < size_) merged.append(ring_[(head_ + i) % kCapacity]);
        head_ = 0;
        size_ = int(merged.size());
        for(int k = 0; k < size_; ++k) ring_[k] = merged[k];
    }
    ring_[(head_ + size_) % kCapacity] = s;
    ++size_;
}

bool ExplorerSpeedGraph::appendSample(const Sample& sample) {
    if(!(sample.bytesPerSecond >= 0) || !std::isfinite(sample.bytesPerSecond) || !std::isfinite(sample.fraction)) return false;
    Sample s = sample;
    s.fraction = std::clamp(s.fraction, 0.0, 1.0);
    if(size_ > 0 && s.fraction < ring_[(head_ + size_ - 1) % kCapacity].fraction) return false;
    pushRing(s);
    rescale();
    update();
    notifyAccessibility();
    return true;
}

void ExplorerSpeedGraph::setSamples(const QVector<Sample>& samples) {
    head_ = 0;
    size_ = 0;
    axisMax_ = 0;
    for(const Sample& s : samples) {
        if(s.bytesPerSecond < 0 || !std::isfinite(s.bytesPerSecond) || !std::isfinite(s.fraction)) continue;
        Sample c = s;
        c.fraction = std::clamp(c.fraction, 0.0, 1.0);
        if(size_ > 0 && c.fraction < ring_[(head_ + size_ - 1) % kCapacity].fraction) continue;
        pushRing(c);
        rescale();
    }
    update();
    notifyAccessibility();
}

QVector<ExplorerSpeedGraph::Sample> ExplorerSpeedGraph::samples() const {
    QVector<Sample> out;
    out.reserve(size_);
    for(int i = 0; i < size_; ++i) out.append(ring_[(head_ + i) % kCapacity]);
    return out;
}

void ExplorerSpeedGraph::clear() {
    head_ = 0;
    size_ = 0;
    axisMax_ = 0;
    currentSpeed_ = -1;
    update();
    notifyAccessibility();
}

void ExplorerSpeedGraph::setCurrentSpeed(double bytesPerSecond) {
    currentSpeed_ = std::isfinite(bytesPerSecond) && bytesPerSecond >= 0 ? bytesPerSecond : -1;
    rescale();
    update();
    notifyAccessibility();
}

double ExplorerSpeedGraph::currentSpeed() const {
    if(currentSpeed_ >= 0) return currentSpeed_;
    return size_ > 0 ? ring_[(head_ + size_ - 1) % kCapacity].bytesPerSecond : 0;
}

bool ExplorerSpeedGraph::hasSpeed() const { return state_ != State::Paused && (size_ > 0 || currentSpeed_ >= 0); }

// Scale rule inferred from successive Windows frames: right after the first sample the curve peaks at about half the plot height;
// it keeps that scale while the peak rises (the tallest frames sat at 60..71 % of the height) and, once it passes ~70 %, the WHOLE
// curve is redrawn smaller by a factor of ~0.69..0.71, i.e. the axis maximum becomes twice the peak. Not measured: shrinking.
void ExplorerSpeedGraph::rescale() {
    double peak = std::max(0.0, currentSpeed_);
    for(int i = 0; i < size_; ++i) peak = std::max(peak, ring_[(head_ + i) % kCapacity].bytesPerSecond);
    if(peak <= 0) { axisMax_ = 0; return; }
    if(axisMax_ <= 0 || peak > kRescaleAbove * axisMax_) axisMax_ = peak / kPeakAfterRescale;
}

double ExplorerSpeedGraph::lineFraction() const {
    if(axisMax_ <= 0) return 0;
    return std::clamp(currentSpeed() / axisMax_, 0.0, 1.0);
}

double ExplorerSpeedGraph::peakFraction() const {
    if(axisMax_ <= 0) return 0;
    double peak = 0;
    for(int i = 0; i < size_; ++i) peak = std::max(peak, ring_[(head_ + i) % kCapacity].bytesPerSecond);
    return std::clamp(peak / axisMax_, 0.0, 1.0);
}

QString ExplorerSpeedGraph::speedText() const {
    if(!hasSpeed()) return QString();
    return itemsMode_ ? ExplorerTransferFormat::itemsSpeedLabel(currentSpeed()) : ExplorerTransferFormat::speedLabel(currentSpeed());
}

void ExplorerSpeedGraph::notifyAccessibility() {
    const QString text = speedText();
    if(text == lastAnnounced_) return;   // the dialog refreshes ~10 times a second: only a changed value is worth an event
    lastAnnounced_ = text;
    ++announcements_;
    if(!QAccessible::isActive()) return;
    QAccessibleValueChangeEvent event(this, text);
    QAccessible::updateAccessibility(&event);
}

bool ExplorerSpeedGraph::event(QEvent* e) {
    if(e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange) update();
    return QWidget::event(e);
}

void ExplorerSpeedGraph::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const qreal dpr = devicePixelRatioF();
    p.scale(1.0 / dpr, 1.0 / dpr);                       // from here on: device pixels
    p.setRenderHint(QPainter::Antialiasing, false);
    const Colors c = colors(dark_, state_);
    const int W = int(std::lround(width() * dpr)), H = int(std::lround(height() * dpr));
    const int t = std::max(1, int(std::floor(dpr)));      // border / ring / grid thickness: whole device pixels
    const int x0 = 2 * t, y0 = 2 * t;                      // plot = inside border and ring
    const int plotW = W - 4 * t, plotH = H - 4 * t;
    const auto dev = [&](double logical) { return int(std::lround(logical * dpr)); };

    p.fillRect(QRect(0, 0, W, H), c.background);
    const bool hasData = size_ > 0;
    const int edge = hasData ? x0 + int(std::lround(std::clamp(progress_, 0.0, 1.0) * plotW)) : x0;
    if(hasData) p.fillRect(QRect(x0, y0, edge - x0, plotH), c.tint);

    for(int k = 1; k <= 9; ++k) {                          // vertical grid
        const int x = dev(1 + kGridStep * k);
        p.fillRect(QRect(x, y0, t, plotH), x < edge ? c.gridIn : c.gridOut);
    }
    for(const int row : kGridRows) {                       // horizontal grid, split at the progress edge
        const int y = dev(row);
        if(hasData && edge > x0) p.fillRect(QRect(x0, y, edge - x0, t), c.gridIn);
        p.fillRect(QRect(hasData ? edge : x0, y, x0 + plotW - (hasData ? edge : x0), t), c.gridOut);
    }

    const int bottom = y0 + plotH;                         // first row below the plot
    if(hasData && axisMax_ > 0) {                          // area under the curve: starts at the left edge at the first sample
        QPolygonF poly;
        const QVector<Sample> all = samples();
        const auto yOf = [&](double v) { return bottom - std::clamp(v / axisMax_, 0.0, 1.0) * plotH; };
        poly << QPointF(x0, bottom) << QPointF(x0, yOf(all.first().bytesPerSecond));
        for(const Sample& s : all) poly << QPointF(x0 + s.fraction * plotW, yOf(s.bytesPerSecond));
        poly << QPointF(poly.last().x(), bottom);
        p.setPen(Qt::NoPen);
        p.setBrush(c.fill);
        p.drawPolygon(poly);
    }

    if(hasSpeed() && axisMax_ > 0) {                       // current-speed line (whole plot width) and its label above it
        const int lineRow = std::clamp(int(std::lround(plotH * (1.0 - lineFraction()))), 0, plotH - 1);
        const int lineY = y0 + lineRow;
        p.fillRect(QRect(x0, lineY, plotW, t), c.line);
        QFont f = font();
        f.setPixelSize(std::max(1, dev(12)));
        p.setFont(f);
        p.setPen(c.label);
        const QFontMetrics fm(f);
        const QString text = speedText();
        const int right = x0 + plotW - dev(4);
        int baseline = lineY - dev(4);                      // measured: the text sits ~4 px above the line
        if(baseline - fm.ascent() < y0) baseline = lineY + dev(4) + fm.ascent();   // no room above (line at the very top)
        p.drawText(QPoint(right - fm.horizontalAdvance(text), baseline), text);
    }

    p.setPen(Qt::NoPen);                                   // ring (over tint and curve alike), then border
    p.setBrush(c.ring);
    p.drawRect(QRect(t, t, W - 2 * t, t));
    p.drawRect(QRect(t, H - 2 * t, W - 2 * t, t));
    p.drawRect(QRect(t, t, t, H - 2 * t));
    p.drawRect(QRect(W - 2 * t, t, t, H - 2 * t));
    p.setBrush(c.border);
    p.drawRect(QRect(0, 0, W, t));
    p.drawRect(QRect(0, H - t, W, t));
    p.drawRect(QRect(0, 0, t, H));
    p.drawRect(QRect(W - t, 0, t, H));
}
