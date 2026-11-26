// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

// Speed graph of the transfer dialog ("Mais detalhes" of the Windows 11 copy dialog): an area chart of the transfer rate against the
// fraction of the bytes already transferred, with a line and a label at the current speed. Measurements: docs/fidelity/transfer-dialog.md.
//  * x axis = fraction of the bytes (the tinted area ends at the progress), y axis = rate, scaled automatically (see rescale());
//  * one sample per second goes in a ring buffer (the oldest pairs are merged, bytes and time conserved, when it is full);
//  * the colours come from a table per theme (dark / light) and state (running / paused); no alpha blending is involved.
class ExplorerSpeedGraph : public QWidget {
    Q_OBJECT
public:
    enum class State { Running, Paused, Cancelling };
    struct Sample {
        double fraction = 0;          // bytes done / total at the end of the interval
        double bytesPerSecond = 0;    // mean rate over the interval
        double intervalSeconds = 0;   // length of the interval (bytes = rate * interval); kept so that merging conserves bytes
    };
    struct Colors {
        QColor background, border, ring;   // outer 1 px border, 1 px ring just inside it, plot background
        QColor fill, tint, gridIn, gridOut; // curve, area up to the progress, grid over the tint, grid beyond the progress
        QColor line, label;                 // current-speed line and its text
    };
    // Measured palette of the theme/state (the Cancelling state keeps the running colours, as on Windows).
    static Colors colors(bool dark, State state);

    // Geometry at 96 dpi / DPR 1 (the measured widget: 395 x 80, border + ring + 391 x 76 plot).
    static constexpr int kWidth = 395, kHeight = 80;

    explicit ExplorerSpeedGraph(QWidget* parent = nullptr);

    bool dark() const { return dark_; }
    void setDark(bool dark);
    State state() const { return state_; }
    void setState(State state);
    double progress() const { return progress_; }
    void setProgress(double fraction);          // 0..1: how far the tinted area reaches

    // One sample per second. Samples must come with a non-decreasing fraction; others are ignored (returns false).
    bool appendSample(const Sample& sample);
    void setSamples(const QVector<Sample>& samples);
    QVector<Sample> samples() const;            // oldest first
    int capacity() const { return kCapacity; }
    void clear();

    // Speed of the line and the label (the latest instantaneous reading; it follows the last sample when never set).
    void setCurrentSpeed(double bytesPerSecond);
    double currentSpeed() const;
    // How many times the value was announced to assistive technology (a repeated, unchanged value is not announced again).
    int accessibilityAnnouncements() const { return announcements_; }
    bool hasSpeed() const;                       // false: no data, or paused (Windows hides line and label while paused)
    // Value (bytes/s) of the top of the plot now, and the position of the line / the curve peak as a fraction of the plot height.
    double axisMax() const { return axisMax_; }
    double lineFraction() const;
    double peakFraction() const;
    // Delete / recycle: the samples are items per second ("Velocidade: 123 itens/s").
    void setItemsMode(bool on) { itemsMode_ = on; }
    bool itemsMode() const { return itemsMode_; }
    QString speedText() const;                   // "Velocidade: 212 MB/s", empty without a speed

    QSize sizeHint() const override { return {kWidth, kHeight}; }

protected:
    void paintEvent(QPaintEvent*) override;
    bool event(QEvent* event) override;

private:
    static constexpr int kCapacity = 1024;
    void rescale();
    void pushRing(const Sample& s);
    void notifyAccessibility();
    int announcements_ = 0;   // value-change announcements made (also counted when no assistive technology listens: testable)
    QString lastAnnounced_;   // value last sent to assistive technology: an unchanged value is not announced again

    // Ring buffer: size_ items starting at head_.
    QVector<Sample> ring_;
    int head_ = 0, size_ = 0;
    bool dark_ = true;
    bool itemsMode_ = false;
    State state_ = State::Running;
    double progress_ = 0;
    double axisMax_ = 0;
    double currentSpeed_ = -1;
};
