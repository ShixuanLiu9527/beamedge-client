#include "ui/widgets/waveform_widget.h"

#include <algorithm>
#include <cmath>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygon>
#include <QWheelEvent>
#include "ui/i18n.h"
#include "ui/widgets/watermark.h"

namespace
{
    const QColor kBackground(26, 26, 26);
    const QColor kPlotBackground(20, 20, 20);
    const QColor kGrid(62, 62, 62);
    const QColor kAxis(190, 190, 190);
    const QColor kWaveform(60, 210, 140);
    const QColor kCursor(235, 235, 235);
    const QColor kPlayhead(235, 235, 235);
    const QColor kMeasureA(255, 159, 67);
    const QColor kMeasureB(200, 200, 200);
    const QColor kOverlay(0, 0, 0, 150);

    int TimeAxisDecimals(double step, double seconds)
    {
        int decimals = seconds >= 100.0 ? 0 : (seconds >= 10.0 ? 1 : 2);
        if (std::isfinite(step) && step > 0.0)
        {
            const int needed = static_cast<int>(
                std::ceil(-std::log10(step) - 1e-9));
            decimals = std::max(decimals, std::max(0, needed));
        }
        return std::clamp(decimals, 0, 9);
    }

    QString FormatTimeAxis(double seconds, double step)
    {
        return QString::number(seconds, 'f', TimeAxisDecimals(step, seconds));
    }
}

beamedge::client::WaveformWidget::WaveformWidget(QWidget *parent)
    : QWidget(parent)
{
    this->setMouseTracking(true);
    this->setMinimumSize(480, 260);
    this->setAutoFillBackground(false);
    this->setFocusPolicy(Qt::StrongFocus);
}

void beamedge::client::WaveformWidget::setBuffer(WaveformBuffer *buffer)
{
    this->buffer_ = buffer;
    this->viewStart_ = 0;
    this->viewSpan_ = 0;
    this->viewSampleRate_ = 0.0;
    this->playheadVisible_ = false;
    this->selecting_ = false;
    this->measureA_ = 1.0 / 3.0;
    this->measureB_ = 2.0 / 3.0;
    this->measureDrag_ = 0;
    this->measureHover_ = 0;
    this->unsetCursor();
    this->update();
}

void beamedge::client::WaveformWidget::setDefaultWindowSeconds(double seconds)
{
    this->defaultWindowSeconds_ = std::max(0.1, seconds);
}

void beamedge::client::WaveformWidget::setViewWindowSeconds(double seconds)
{
    if (seconds <= 0.0)
        return;
    this->defaultWindowSeconds_ = seconds;
    const double fs = this->buffer_ != nullptr ? this->buffer_->sampleRateHz() : 0.0;
    if (fs > 0.0)
    {
        this->viewSpan_ = std::max<qint64>(16, static_cast<qint64>(seconds * fs));
        this->viewSampleRate_ = fs;
        this->ensureView();
    }
    this->update();
}

void beamedge::client::WaveformWidget::setAutoFollow(bool enabled)
{
    this->setAutoFollowInternal(enabled);
    this->update();
}

void beamedge::client::WaveformWidget::setAutoFollowInternal(bool enabled)
{
    if (this->autoFollow_ == enabled)
        return;
    this->autoFollow_ = enabled;
    emit this->autoFollowChanged(enabled);
}

void beamedge::client::WaveformWidget::setFrozen(bool frozen)
{
    this->frozen_ = frozen;
    this->update();
}

void beamedge::client::WaveformWidget::resetView()
{
    const double fs = this->buffer_ != nullptr ? this->buffer_->sampleRateHz() : 0.0;
    if (fs > 0.0)
    {
        this->viewSpan_ = std::max<qint64>(16, static_cast<qint64>(this->defaultWindowSeconds_ * fs));
        this->viewSampleRate_ = fs;
    }
    this->setAutoFollowInternal(true);
    this->ensureView();
    this->update();
}

void beamedge::client::WaveformWidget::setViewRange(qint64 startSample, qint64 spanSamples)
{
    if (spanSamples <= 0)
        spanSamples = this->currentSpanSamples();
    this->viewSpan_ = std::max<qint64>(16, spanSamples);
    this->viewStart_ = startSample;
    if (this->buffer_ != nullptr)
        this->viewSampleRate_ = this->buffer_->sampleRateHz();
    this->setAutoFollowInternal(false);
    this->ensureView();
    this->update();
}

qint64 beamedge::client::WaveformWidget::viewSpanSamples() const
{
    return this->viewSpan_ > 0 ? this->viewSpan_ : this->currentSpanSamples();
}

void beamedge::client::WaveformWidget::setPlayheadSample(qint64 sample, bool visible)
{
    this->playheadSample_ = sample;
    this->playheadVisible_ = visible;
    this->update();
}

void beamedge::client::WaveformWidget::setSelectionEnabled(bool enabled)
{
    this->selectionEnabled_ = enabled;
    if (!enabled)
        this->selecting_ = false;
    this->setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    this->update();
}

void beamedge::client::WaveformWidget::zoomTime(double factor)
{
    if (this->buffer_ == nullptr || factor <= 0.0)
        return;
    const QRect plot = this->plotRect();
    this->zoomX(factor, plot.center().x());
}

void beamedge::client::WaveformWidget::panTime(double fractionOfSpan)
{
    if (this->buffer_ == nullptr || this->viewSpan_ <= 0 || fractionOfSpan == 0.0)
        return;
    this->ensureView();
    this->viewStart_ += static_cast<qint64>(static_cast<double>(this->viewSpan_) * fractionOfSpan);
    this->setAutoFollowInternal(false);
    this->ensureView();
    this->update();
}

void beamedge::client::WaveformWidget::setYMode(YMode mode)
{
    this->yMode_ = mode;
    this->update();
}

void beamedge::client::WaveformWidget::setYFixedRange(double minimum, double maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || maximum <= minimum)
        return;
    this->yFixedMin_ = minimum;
    this->yFixedMax_ = maximum;
    this->yMode_ = YMode::FixedRange;
    this->update();
}

void beamedge::client::WaveformWidget::setYZeroRange(double amplitude)
{
    if (!std::isfinite(amplitude) || amplitude <= 0.0)
        return;
    this->yZeroRange_ = amplitude;
    this->yMode_ = YMode::ZeroCenterFixed;
    this->update();
}

void beamedge::client::WaveformWidget::setMeasureCursorsVisible(bool visible)
{
    this->measureCursorsVisible_ = visible;
    if (!visible)
    {
        this->measureDrag_ = 0;
        this->measureHover_ = 0;
        this->unsetCursor();
    }
    this->update();
}

QRect beamedge::client::WaveformWidget::plotRect() const
{
    return QRect(76, 28, std::max(50, this->width() - 96), std::max(50, this->height() - 62));
}

qint64 beamedge::client::WaveformWidget::currentSpanSamples() const
{
    if (this->buffer_ != nullptr && this->buffer_->sampleRateHz() > 0.0)
        return std::max<qint64>(16, static_cast<qint64>(this->defaultWindowSeconds_ * this->buffer_->sampleRateHz()));
    return 1024;
}

void beamedge::client::WaveformWidget::ensureView()
{
    if (this->buffer_ == nullptr)
        return;
    const double fs = this->buffer_->sampleRateHz();
    if (fs > 0.0 && std::abs(fs - this->viewSampleRate_) > 1e-6)
    {
        this->viewSpan_ = std::max<qint64>(16, static_cast<qint64>(this->defaultWindowSeconds_ * fs));
        this->viewSampleRate_ = fs;
    }
    if (this->viewSpan_ <= 0)
        this->viewSpan_ = this->currentSpanSamples();

    const qint64 first = this->buffer_->firstSampleIndex();
    const qint64 last = this->buffer_->lastSampleIndex();
    if (last <= first)
    {
        this->viewStart_ = 0;
        return;
    }
    if (this->autoFollow_ && !this->frozen_)
    {
        this->viewStart_ = std::max(first, last - this->viewSpan_);
        if (last - first < this->viewSpan_)
            this->viewStart_ = first;
    }
    else
    {
        const qint64 min_start = first - this->viewSpan_ / 2;
        const qint64 max_start = last;
        this->viewStart_ = std::max(min_start, std::min(this->viewStart_, max_start));
    }
}

void beamedge::client::WaveformWidget::zoomX(double factor, int anchorX)
{
    if (this->buffer_ == nullptr || factor <= 0.0)
        return;
    this->ensureView();
    const QRect plot = this->plotRect();
    const qint64 anchor_sample = this->xToSample(std::max(plot.left(), std::min(anchorX, plot.right())));
    const double relative = this->viewSpan_ > 0
                                ? static_cast<double>(anchor_sample - this->viewStart_) / static_cast<double>(this->viewSpan_)
                                : 0.5;
    const qint64 maximum = std::max<qint64>(this->viewSpan_, static_cast<qint64>(this->buffer_->capacity()));
    qint64 new_span = static_cast<qint64>(static_cast<double>(this->viewSpan_) * factor);
    new_span = std::max<qint64>(16, std::min(new_span, std::max<qint64>(maximum, 16)));
    const qint64 new_start = anchor_sample - static_cast<qint64>(relative * static_cast<double>(new_span));
    this->viewSpan_ = new_span;
    this->viewStart_ = new_start;
    this->setAutoFollowInternal(false);
    this->ensureView();
    this->update();
}

void beamedge::client::WaveformWidget::zoomY(double factor, int anchorY)
{
    if (this->buffer_ == nullptr || factor <= 0.0)
        return;
    this->ensureView();
    const QRect plot = this->plotRect();
    const qint64 first = std::max(this->viewStart_, this->buffer_->firstSampleIndex());
    const qint64 last = std::min(this->viewStart_ + this->viewSpan_, this->buffer_->lastSampleIndex());
    float minimum = -1.0f;
    float maximum = 1.0f;
    this->yRangeForView(first, last, &minimum, &maximum);
    const double range = std::max(1e-9, static_cast<double>(maximum - minimum));
    const double anchor_ratio = plot.height() > 0
                                    ? static_cast<double>(plot.bottom() - std::max(plot.top(), std::min(anchorY, plot.bottom()))) / static_cast<double>(plot.height())
                                    : 0.5;
    const double anchor_value = minimum + anchor_ratio * range;
    const double new_range = std::max(1e-9, range * factor);
    this->yFixedMin_ = anchor_value - anchor_ratio * new_range;
    this->yFixedMax_ = this->yFixedMin_ + new_range;
    this->yMode_ = YMode::FixedRange;
    emit this->yViewChanged(static_cast<int>(this->yMode_), this->yFixedMin_, this->yFixedMax_);
    this->update();
}

qint64 beamedge::client::WaveformWidget::xToSample(int x) const
{
    const QRect plot = this->plotRect();
    if (plot.width() <= 0)
        return this->viewStart_;
    const double ratio = std::max(0.0, std::min(1.0, static_cast<double>(x - plot.left()) / static_cast<double>(plot.width())));
    return this->viewStart_ + static_cast<qint64>(ratio * static_cast<double>(this->viewSpan_));
}

int beamedge::client::WaveformWidget::sampleToX(qint64 sample) const
{
    const QRect plot = this->plotRect();
    if (this->viewSpan_ <= 0)
        return plot.left();
    const double ratio = static_cast<double>(sample - this->viewStart_) / static_cast<double>(this->viewSpan_);
    return plot.left() + static_cast<int>(ratio * plot.width());
}

void beamedge::client::WaveformWidget::yRangeForView(qint64 first, qint64 last,
                                                  float *minimum, float *maximum) const
{
    if (minimum == nullptr || maximum == nullptr)
        return;
    *minimum = -1.0f;
    *maximum = 1.0f;

    if (this->yMode_ == YMode::FixedRange)
    {
        *minimum = static_cast<float>(this->yFixedMin_);
        *maximum = static_cast<float>(this->yFixedMax_);
        if (*maximum <= *minimum)
            *maximum = *minimum + 1.0f;
        return;
    }
    if (this->yMode_ == YMode::ZeroCenterFixed)
    {
        const float amplitude = static_cast<float>(std::max(1e-9, this->yZeroRange_));
        *minimum = -amplitude;
        *maximum = amplitude;
        return;
    }

    float data_min = -1.0f;
    float data_max = 1.0f;
    if (this->buffer_ != nullptr)
        this->buffer_->minMax(first, last, &data_min, &data_max);

    if (this->yMode_ == YMode::ZeroCenterAdaptive)
    {
        const float amplitude = std::max(0.01f, std::max(std::abs(data_min), std::abs(data_max)) * 1.1f);
        *minimum = -amplitude;
        *maximum = amplitude;
        return;
    }

    const float range = data_max - data_min;
    const float margin = std::max(0.01f, range * 0.1f);
    *minimum = data_min - margin;
    *maximum = data_max + margin;
    if (*maximum - *minimum < 0.02f)
    {
        const float center = (*minimum + *maximum) * 0.5f;
        *minimum = center - 0.01f;
        *maximum = center + 0.01f;
    }
}

void beamedge::client::WaveformWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath background_path;
    background_path.addRoundedRect(QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    painter.fillPath(background_path, kBackground);
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRect plot = this->plotRect();

    if (this->buffer_ == nullptr || this->buffer_->count() <= 0)
    {
        this->drawNoData(painter);
        return;
    }
    this->ensureView();

    const qint64 first = std::max(this->viewStart_, this->buffer_->firstSampleIndex());
    const qint64 last = std::min(this->viewStart_ + this->viewSpan_, this->buffer_->lastSampleIndex());
    if (last <= first)
    {
        this->drawNoData(painter);
        return;
    }
    painter.fillRect(plot, kPlotBackground);

    float minimum = -1.0f;
    float maximum = 1.0f;
    this->yRangeForView(first, last, &minimum, &maximum);

    const double fs = this->buffer_->sampleRateHz();
    const double view_seconds = fs > 0.0 ? static_cast<double>(this->viewSpan_) / fs : 0.0;
    const double time_tick_step = view_seconds / 5.0;
    painter.setPen(QPen(kGrid, 1));
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (int i = 0; i <= 5; i++)
    {
        const int x = plot.left() + plot.width() * i / 5;
        painter.drawLine(x, plot.top(), x, plot.bottom());
        if (fs > 0.0)
        {
            const double seconds = (this->viewStart_ + this->viewSpan_ * i / 5.0) / fs;
            painter.setPen(kAxis);
            painter.drawText(QRect(x - 52, plot.bottom() + 4, 104, 18), Qt::AlignHCenter | Qt::AlignTop,
                             FormatTimeAxis(seconds, time_tick_step));
            painter.setPen(QPen(kGrid, 1));
        }
    }
    for (int i = 0; i <= 4; i++)
    {
        const int y = plot.top() + plot.height() * i / 4;
        painter.drawLine(plot.left(), y, plot.right(), y);
        const double value = maximum - (maximum - minimum) * i / 4.0;
        painter.setPen(kAxis);
        painter.drawText(QRect(0, y - 9, plot.left() - 8, 18), Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(value, 'e', 1));
        painter.setPen(QPen(kGrid, 1));
    }
    if (minimum < 0.0f && maximum > 0.0f)
    {
        const int zero_y = plot.bottom() - static_cast<int>(
            (0.0f - minimum) / (maximum - minimum) * plot.height());
        painter.setPen(QPen(kAxis, 1, Qt::DashLine));
        painter.drawLine(plot.left(), zero_y, plot.right(), zero_y);
    }

    painter.setClipRect(plot);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(kWaveform, 1.2));
    const qint64 visible = last - first;
    if (visible > plot.width())
    {
        for (int x = plot.left(); x <= plot.right(); x++)
        {
            const qint64 begin = this->xToSample(x);
            const qint64 end = std::max(begin + 1, this->xToSample(x + 1));
            float min_value = 0.0f;
            float max_value = 0.0f;
            if (!this->buffer_->minMax(begin, end, &min_value, &max_value))
                continue;
            const int y1 = plot.bottom() - static_cast<int>((min_value - minimum) / (maximum - minimum) * plot.height());
            const int y2 = plot.bottom() - static_cast<int>((max_value - minimum) / (maximum - minimum) * plot.height());
            painter.drawLine(x, y1, x, y2);
        }
    }
    else
    {
        QPainterPath path;
        bool first_point = true;
        for (qint64 index = first; index < last; ++index)
        {
            float value = 0.0f;
            if (!this->buffer_->sampleAt(index, &value))
                continue;
            const int x = this->sampleToX(index);
            const int y = plot.bottom() - static_cast<int>((value - minimum) / (maximum - minimum) * plot.height());
            if (first_point)
            {
                path.moveTo(x, y);
                first_point = false;
            }
            else
            {
                path.lineTo(x, y);
            }
        }
        painter.drawPath(path);
    }
    painter.setClipping(false);

    this->drawSelection(painter);
    this->drawPlayhead(painter);
    if (this->measureCursorsVisible_)
        this->drawMeasureCursors(painter);
    this->drawOverlay(painter);

    painter.setPen(kAxis);
    painter.setFont(this->font());
    const double window_seconds = this->viewSpan_ / std::max(1.0, fs);
    const int window_decimals = std::clamp(
        static_cast<int>(std::ceil(-std::log10(std::max(1e-9, window_seconds)) - 1e-9)) + 1,
        2, 9);
    const QString info = I18N("fs=%1 Hz  窗口=%2 s  样本=%3")
                             .arg(fs, 0, 'f', 0)
                             .arg(window_seconds, 0, 'f', window_decimals)
                             .arg(this->buffer_->count());
    painter.drawText(QRect(plot.left(), 4, plot.width(), 20), Qt::AlignLeft | Qt::AlignVCenter, info);
    const QFontMetrics metrics(this->font());
    int right_reserved = 0;
    if (this->measureCursorsVisible_ && fs > 0.0 && this->viewSpan_ > 0)
    {
        const double delta_seconds =
            std::abs(this->measureB_ - this->measureA_) * this->viewSpan_ / fs;
        const int delta_decimals = std::clamp(
            std::max(3, static_cast<int>(std::ceil(
                            -std::log10(std::max(1e-9, delta_seconds)) - 1e-9))),
            3, 9);
        const IntervalStats stats = this->measureIntervalStats();
        QString measure_text =
            QStringLiteral("Δt=%1 s").arg(delta_seconds, 0, 'f', delta_decimals);
        if (stats.valid)
        {
            measure_text += QStringLiteral("  RMS=%1  P-P=%2")
                                .arg(stats.rms, 0, 'f', 5)
                                .arg(stats.peakToPeak, 0, 'f', 5);
        }
        painter.setPen(kMeasureA);
        const int measure_width = metrics.horizontalAdvance(measure_text);
        right_reserved = measure_width + 10;
        painter.drawText(QRect(plot.right() - measure_width - 4, 4, measure_width + 4, 20),
                         Qt::AlignRight | Qt::AlignVCenter, measure_text);
    }
    if (this->frozen_)
    {
        painter.setPen(kCursor);
        const QString frozen_text = I18N("已冻结(后台仍在接收)");
        const int frozen_width = metrics.horizontalAdvance(frozen_text);
        painter.drawText(QRect(plot.right() - right_reserved - frozen_width - 12, 4,
                               frozen_width + 4, 20),
                         Qt::AlignRight | Qt::AlignVCenter, frozen_text);
    }
}

void beamedge::client::WaveformWidget::drawNoData(QPainter &painter)
{
    drawEmptyState(painter, this->rect(), I18N("等待波束形成数据..."), kAxis);
}

void beamedge::client::WaveformWidget::drawSelection(QPainter &painter)
{
    if (!this->selecting_ || this->buffer_ == nullptr)
        return;

    const QRect plot = this->plotRect();
    const qint64 start = std::min(this->selectionAnchorSample_, this->selectionCurrentSample_);
    const qint64 end = std::max(this->selectionAnchorSample_, this->selectionCurrentSample_);
    if (end <= start)
        return;

    const int anchor_x = std::max(plot.left(), std::min(plot.right(), this->sampleToX(start)));
    const int current_x = std::max(plot.left(), std::min(plot.right(), this->sampleToX(end)));
    const int left_x = std::min(anchor_x, current_x);
    const int right_x = std::max(anchor_x, current_x);
    const QRect selection(QPoint(left_x, plot.top()), QPoint(right_x, plot.bottom()));
    painter.fillRect(selection, QColor(210, 210, 210, 55));
    painter.setPen(QPen(QColor(210, 210, 210), 1, Qt::DashLine));
    painter.drawRect(selection);

    const double fs = this->buffer_->sampleRateHz();
    if (fs <= 0.0)
        return;
    const QString text = I18N("段 %1 - %2 s")
                             .arg(static_cast<double>(start) / fs, 0, 'f', 3)
                             .arg(static_cast<double>(end) / fs, 0, 'f', 3);
    const QFontMetrics metrics(this->font());
    const int text_width = metrics.horizontalAdvance(text) + 16;
    int text_x = left_x + 6;
    if (text_x + text_width > plot.right())
        text_x = std::max(plot.left() + 4, plot.right() - text_width - 4);
    const QRect text_rect(text_x, plot.top() + 6, text_width, 24);
    QPainterPath label_path;
    label_path.addRoundedRect(QRectF(text_rect).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    painter.fillPath(label_path, kOverlay);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(210, 210, 210), 1));
    painter.drawPath(label_path);
    painter.drawText(text_rect.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
}

void beamedge::client::WaveformWidget::drawPlayhead(QPainter &painter)
{
    if (!this->playheadVisible_ || this->buffer_ == nullptr || this->viewSpan_ <= 0)
        return;
    if (this->playheadSample_ < this->viewStart_ ||
        this->playheadSample_ > this->viewStart_ + this->viewSpan_)
        return;

    const QRect plot = this->plotRect();
    const int x = this->sampleToX(this->playheadSample_);
    if (x < plot.left() || x > plot.right())
        return;

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(kPlayhead, 1.4));
    painter.drawLine(x, plot.top(), x, plot.bottom());
    painter.setPen(Qt::NoPen);
    painter.setBrush(kPlayhead);
    QPolygon marker;
    marker << QPoint(x - 5, plot.top()) << QPoint(x + 5, plot.top()) << QPoint(x, plot.top() + 8);
    painter.drawPolygon(marker);
    painter.setBrush(Qt::NoBrush);
}

void beamedge::client::WaveformWidget::drawMeasureCursors(QPainter &painter)
{
    if (this->buffer_ == nullptr || this->viewSpan_ <= 0)
        return;
    const QRect plot = this->plotRect();
    const auto draw_one = [&](double fraction, const QColor &color, const QString &label,
                              bool active)
    {
        const int x = plot.left() + qRound(fraction * std::max(1, plot.width() - 1));
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(active ? color.lighter(145) : color,
                            active ? 2.4 : 1.2, Qt::DashLine));
        painter.drawLine(x, plot.top(), x, plot.bottom());
        const QRectF label_rect(x - (active ? 12 : 9), plot.top() + 2,
                                active ? 24 : 18, active ? 18 : 16);
        painter.setPen(Qt::NoPen);
        painter.setBrush(active ? color.lighter(120) : color);
        painter.drawRoundedRect(label_rect, 2, 2);
        if (active)
        {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(255, 255, 255, 210), 1.0));
            painter.drawRoundedRect(label_rect.adjusted(-1.5, -1.5, 1.5, 1.5), 3, 3);
        }
        painter.setPen(QColor(26, 26, 26));
        painter.setFont(this->font());
        painter.drawText(label_rect, Qt::AlignCenter, label);
        painter.setBrush(Qt::NoBrush);
    };
    const bool a_active = this->measureDrag_ == 1 ||
                          (this->measureDrag_ == 0 && this->measureHover_ == 1);
    const bool b_active = this->measureDrag_ == 2 ||
                          (this->measureDrag_ == 0 && this->measureHover_ == 2);
    draw_one(this->measureA_, kMeasureA, QStringLiteral("A"), a_active);
    draw_one(this->measureB_, kMeasureB, QStringLiteral("B"), b_active);
}

beamedge::client::WaveformWidget::IntervalStats
beamedge::client::WaveformWidget::measureIntervalStats() const
{
    IntervalStats stats;
    if (this->buffer_ == nullptr || this->viewSpan_ <= 0)
        return stats;
    if (this->statsClock_.isValid() && this->statsClock_.elapsed() < 250 &&
        this->cachedStatsA_ == this->measureA_ && this->cachedStatsB_ == this->measureB_)
        return this->cachedStats_;

    qint64 a = this->xToSample(this->plotRect().left() +
                               qRound(this->measureA_ * std::max(1, this->plotRect().width() - 1)));
    qint64 b = this->xToSample(this->plotRect().left() +
                               qRound(this->measureB_ * std::max(1, this->plotRect().width() - 1)));
    if (a > b)
        std::swap(a, b);
    const qint64 first = std::max(a, this->buffer_->firstSampleIndex());
    const qint64 last = std::min(b + 1, this->buffer_->lastSampleIndex());
    if (last - first < 2)
        return stats;

    QVector<float> samples;
    const qint64 count = this->buffer_->copyRange(first, last, &samples);
    if (count < 2 || samples.isEmpty())
        return stats;

    double sum_squares = 0.0;
    float minimum = samples.first();
    float maximum = samples.first();
    for (float value : samples)
    {
        sum_squares += static_cast<double>(value) * static_cast<double>(value);
        minimum = std::min(minimum, value);
        maximum = std::max(maximum, value);
    }
    stats.valid = true;
    stats.rms = std::sqrt(sum_squares / static_cast<double>(samples.size()));
    stats.peakToPeak = static_cast<double>(maximum) - static_cast<double>(minimum);
    this->cachedStats_ = stats;
    this->cachedStatsA_ = this->measureA_;
    this->cachedStatsB_ = this->measureB_;
    this->statsClock_.restart();
    return stats;
}

int beamedge::client::WaveformWidget::measureCursorAt(const QPoint &position) const
{
    const QRect plot = this->plotRect();
    if (!plot.contains(position) || this->viewSpan_ <= 0)
        return 0;
    const int ax = plot.left() + qRound(this->measureA_ * std::max(1, plot.width() - 1));
    const int bx = plot.left() + qRound(this->measureB_ * std::max(1, plot.width() - 1));
    if (qAbs(position.x() - ax) <= 6)
        return 1;
    if (qAbs(position.x() - bx) <= 6)
        return 2;
    return 0;
}

void beamedge::client::WaveformWidget::drawOverlay(QPainter &painter)
{
    if (!this->cursorVisible_ || this->buffer_ == nullptr)
        return;
    const QRect plot = this->plotRect();
    if (!plot.contains(this->cursorPos_))
        return;
    const qint64 sample = this->xToSample(this->cursorPos_.x());
    float value = 0.0f;
    const bool has_value = this->buffer_->sampleAt(sample, &value);
    painter.setPen(QPen(kCursor, 1, Qt::DashLine));
    painter.drawLine(this->cursorPos_.x(), plot.top(), this->cursorPos_.x(), plot.bottom());
    if (!has_value)
        return;
    const double fs = this->buffer_->sampleRateHz();
    const int time_decimals = std::clamp(
        static_cast<int>(std::ceil(std::log10(std::max(1.0, fs)))) + 1, 5, 9);
    const QString text = QStringLiteral("t=%1 s  sample=%2  A=%3")
                             .arg(fs > 0.0 ? sample / fs : 0.0, 0, 'f', time_decimals)
                             .arg(sample)
                             .arg(value, 0, 'f', 5);
    const QFontMetrics metrics(this->font());
    const QRect text_rect(plot.left() + 8, plot.top() + 6, metrics.horizontalAdvance(text) + 16, 24);
    QPainterPath label_path;
    label_path.addRoundedRect(QRectF(text_rect).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    painter.fillPath(label_path, kOverlay);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(kCursor, 1));
    painter.drawPath(label_path);
    painter.drawText(text_rect.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
}

void beamedge::client::WaveformWidget::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y();
    if (delta == 0)
        return;
    const double factor = delta > 0 ? 0.8 : 1.25;
    if (event->modifiers() & Qt::ControlModifier)
        this->zoomY(factor, event->position().toPoint().y());
    else
        this->zoomX(factor, event->position().toPoint().x());
    event->accept();
}

void beamedge::client::WaveformWidget::mousePressEvent(QMouseEvent *event)
{
    const QPoint position = event->position().toPoint();
    if (this->plotRect().contains(position))
    {
        if (event->button() == Qt::LeftButton && this->measureCursorsVisible_)
        {
            const int measure = this->measureCursorAt(position);
            if (measure != 0)
            {
                this->measureDrag_ = measure;
                this->measureHover_ = measure;
                this->cursorVisible_ = false;
                this->update();
                event->accept();
                return;
            }
        }
        if (event->button() == Qt::LeftButton && this->selectionEnabled_)
        {
            this->selecting_ = true;
            this->selectionAnchorSample_ = this->xToSample(position.x());
            this->selectionCurrentSample_ = this->selectionAnchorSample_;
            this->selectionAnchorX_ = position.x();
            this->cursorPos_ = position;
            this->cursorVisible_ = true;
            this->update();
            emit this->selectionStarted();
            event->accept();
            return;
        }
        if (event->button() == Qt::LeftButton ||
            event->button() == Qt::RightButton ||
            event->button() == Qt::MiddleButton)
        {
            this->dragging_ = true;
            this->lastMousePos_ = position;
            this->cursorPos_ = position;
            this->cursorVisible_ = true;
            this->update();
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void beamedge::client::WaveformWidget::mouseMoveEvent(QMouseEvent *event)
{
    this->cursorPos_ = event->position().toPoint();
    this->cursorVisible_ = this->plotRect().contains(this->cursorPos_);
    if (this->measureDrag_ != 0)
    {
        const QRect plot = this->plotRect();
        const double fraction = std::clamp(
            static_cast<double>(this->cursorPos_.x() - plot.left()) /
                std::max(1, plot.width() - 1),
            0.0, 1.0);
        if (this->measureDrag_ == 1)
            this->measureA_ = fraction;
        else
            this->measureB_ = fraction;
        this->measureHover_ = this->measureDrag_;
        this->cursorVisible_ = false;
        this->update();
        QWidget::mouseMoveEvent(event);
        return;
    }
    this->measureHover_ = this->measureCursorsVisible_
                              ? this->measureCursorAt(this->cursorPos_)
                              : 0;
    if (this->measureHover_ != 0)
        this->setCursor(Qt::SplitHCursor);
    else
        this->unsetCursor();
    if (this->selecting_)
    {
        this->selectionCurrentSample_ = this->xToSample(this->cursorPos_.x());
        this->update();
        QWidget::mouseMoveEvent(event);
        return;
    }
    if (this->dragging_ && this->buffer_ != nullptr)
    {
        const QRect plot = this->plotRect();
        const int dx = this->cursorPos_.x() - this->lastMousePos_.x();
        if (plot.width() > 0 && dx != 0)
        {
            const qint64 delta = -static_cast<qint64>(static_cast<double>(dx) * this->viewSpan_ / plot.width());
            this->viewStart_ += delta;
            this->setAutoFollowInternal(false);
            this->ensureView();
            this->lastMousePos_ = this->cursorPos_;
        }
    }
    this->update();
    QWidget::mouseMoveEvent(event);
}

void beamedge::client::WaveformWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && this->measureDrag_ != 0)
    {
        this->measureDrag_ = 0;
        this->measureHover_ = this->measureCursorsVisible_
                              ? this->measureCursorAt(this->cursorPos_)
                              : 0;
        if (this->measureHover_ != 0)
            this->setCursor(Qt::SplitHCursor);
        else
            this->unsetCursor();
        this->update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton)
    {
        if (this->selecting_)
        {
            this->selecting_ = false;
            const int distance = qAbs(event->position().toPoint().x() - this->selectionAnchorX_);
            if (distance >= 3)
            {
                const qint64 start = std::min(this->selectionAnchorSample_, this->selectionCurrentSample_);
                const qint64 end = std::max(this->selectionAnchorSample_, this->selectionCurrentSample_);
                if (end > start)
                    emit this->rangeSelected(start, end);
            }
            this->update();
        }
        this->dragging_ = false;
    }
    else if (event->button() == Qt::RightButton || event->button() == Qt::MiddleButton)
    {
        this->dragging_ = false;
    }
    QWidget::mouseReleaseEvent(event);
}

void beamedge::client::WaveformWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        emit this->resetViewRequested();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void beamedge::client::WaveformWidget::leaveEvent(QEvent *event)
{
    this->cursorVisible_ = false;
    if (this->measureDrag_ == 0)
    {
        this->measureHover_ = 0;
        this->unsetCursor();
    }
    this->update();
    QWidget::leaveEvent(event);
}
