#include "ui/widgets/inference_bar_widget.h"

#include <algorithm>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include "core/inference_utils.h"
#include "ui/i18n.h"

namespace
{
    const QColor kBackground(16, 24, 32);
    const QColor kPlotBackground(12, 20, 28);
    const QColor kGrid(42, 58, 74);
    const QColor kAxis(170, 190, 210);
    const QColor kText(225, 235, 245);
    const QColor kBar(60, 210, 140);
    const QColor kMaxBar(255, 185, 60);
    constexpr int kRowHeight = 24;
}

beamedge::client::InferenceBarWidget::InferenceBarWidget(QWidget *parent)
    : QWidget(parent)
{
    this->setMouseTracking(true);
    this->setMinimumWidth(160);
    this->setMinimumHeight(160);
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::MinimumExpanding);
}

void beamedge::client::InferenceBarWidget::setInferenceFrame(const InferenceFrame &frame)
{
    this->frame_ = frame;
    this->percentages_ = normalizeInferencePercent(frame.values);
    this->argMax_ = inferenceArgMax(frame.values);
    this->hasFrame_ = !frame.values.isEmpty();
    this->hoverIndex_ = -1;
    const int count = std::max(1, static_cast<int>(frame.values.size()));
    this->setMinimumHeight(80 + count * kRowHeight);
    this->updateGeometry();
    this->update();
}

void beamedge::client::InferenceBarWidget::setExpectedLength(int length)
{
    this->expectedLength_ = std::max(0, length);
    this->update();
}

void beamedge::client::InferenceBarWidget::clear()
{
    this->frame_ = InferenceFrame();
    this->percentages_.clear();
    this->argMax_ = -1;
    this->hoverIndex_ = -1;
    this->hasFrame_ = false;
    this->setMinimumHeight(160);
    this->updateGeometry();
    this->update();
}

QSize beamedge::client::InferenceBarWidget::sizeHint() const
{
    const int count = std::max(1, static_cast<int>(this->frame_.values.size()));
    return QSize(220, 80 + count * kRowHeight);
}

QSize beamedge::client::InferenceBarWidget::minimumSizeHint() const
{
    const int count = std::max(1, static_cast<int>(this->frame_.values.size()));
    return QSize(160, 80 + count * kRowHeight);
}

QRect beamedge::client::InferenceBarWidget::plotRect() const
{
    return QRect(44, 62, std::max(48, this->width() - 100), std::max(50, this->height() - 96));
}

int beamedge::client::InferenceBarWidget::barIndexAt(int y) const
{
    if (!this->hasFrame_ || this->frame_.values.isEmpty())
        return -1;
    const QRect plot = this->plotRect();
    if (y < plot.top() || y > plot.bottom())
        return -1;
    const int count = static_cast<int>(this->frame_.values.size());
    const double slot = static_cast<double>(plot.height()) / count;
    if (slot <= 0.0)
        return -1;
    return std::max(0, std::min(count - 1, static_cast<int>((y - plot.top()) / slot)));
}

void beamedge::client::InferenceBarWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath background_path;
    background_path.addRoundedRect(QRectF(this->rect()).adjusted(0.5, 0.5, -8.5, -0.5), 10, 10);
    painter.fillPath(background_path, kBackground);
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRect plot = this->plotRect();
    painter.fillRect(plot, kPlotBackground);

    painter.setPen(kText);
    painter.drawText(QRect(16, 8, this->width() - 32, 20), Qt::AlignLeft | Qt::AlignVCenter,
                     I18N("推理结果"));
    painter.setPen(kAxis);
    QString subtitle;
    if (this->hasFrame_)
    {
        subtitle = QStringLiteral("N=%1  seq=%2  #%3")
                       .arg(this->frame_.values.size())
                       .arg(this->frame_.sequence)
                       .arg(this->argMax_);
        if (this->expectedLength_ > 0 && this->expectedLength_ != this->frame_.values.size())
            subtitle += I18N("  期望 N=%1").arg(this->expectedLength_);
    }
    else if (this->expectedLength_ > 0)
    {
        subtitle = I18N("等待推理数据, 期望 N=%1").arg(this->expectedLength_);
    }
    else
    {
        subtitle = I18N("等待推理数据");
    }
    painter.drawText(QRect(16, 26, this->width() - 32, 18), Qt::AlignLeft | Qt::AlignVCenter, subtitle);

    const int steps = plot.width() >= 150 ? 4 : 2;
    for (int i = 0; i <= steps; ++i)
    {
        const int x = plot.left() + plot.width() * i / steps;
        painter.setPen(QPen(kGrid, 1));
        painter.drawLine(x, plot.top(), x, plot.bottom());
        painter.setPen(kAxis);
        painter.drawText(QRect(x - 20, plot.bottom() + 4, 40, 16),
                         Qt::AlignHCenter | Qt::AlignTop,
                         QStringLiteral("%1%").arg(i * 100 / steps));
    }

    if (!this->hasFrame_ || this->percentages_.isEmpty())
    {
        painter.setPen(kAxis);
        painter.drawText(plot, Qt::AlignCenter, I18N("等待推理数据..."));
        return;
    }

    const int count = static_cast<int>(this->percentages_.size());
    const double slot = static_cast<double>(plot.height()) / count;
    const double bar_height = std::max(2.0, std::min(22.0, slot * 0.62));
    const bool show_value = slot >= 18.0;
    const bool show_index = slot >= 12.0;

    for (int i = 0; i < count; ++i)
    {
        const double percent = std::max(0.0, std::min(100.0, this->percentages_.at(i)));
        const int bar_width = std::max(1, static_cast<int>(percent * plot.width() / 100.0));
        const int bar_top = plot.top() + static_cast<int>(slot * i + (slot - bar_height) / 2.0);
        const QRect bar(plot.left(), bar_top, bar_width, std::max(1, static_cast<int>(bar_height)));
        QColor color = (i == this->argMax_) ? kMaxBar : kBar;
        if (i == this->hoverIndex_)
            color = color.lighter(125);
        painter.fillRect(bar, color);

        painter.setPen(kAxis);
        if (show_index)
        {
            painter.drawText(QRect(4, bar_top - 2, plot.left() - 10,
                                   static_cast<int>(bar_height) + 4),
                             Qt::AlignRight | Qt::AlignVCenter,
                             QStringLiteral("#%1").arg(i));
        }
        if (show_value)
        {
            painter.drawText(QRect(bar.right() + 3, bar_top - 2, 34,
                                   static_cast<int>(bar_height) + 4),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QStringLiteral("%1%").arg(percent, 0, 'f', 0));
        }
    }
}

void beamedge::client::InferenceBarWidget::mouseMoveEvent(QMouseEvent *event)
{
    const int index = this->barIndexAt(event->position().toPoint().y());
    if (index != this->hoverIndex_)
    {
        this->hoverIndex_ = index;
        this->update();
    }
    if (index >= 0 && index < this->frame_.values.size())
    {
        const qint32 raw = this->frame_.values.at(index);
        QToolTip::showText(
            event->globalPosition().toPoint(),
            QStringLiteral("index: #%1\nraw Q31: %2\nQ31 value: %3\nbar: %4%")
                .arg(index)
                .arg(raw)
                .arg(inferenceQ31ToDouble(raw), 0, 'f', 6)
                .arg(index < this->percentages_.size() ? this->percentages_.at(index) : 0.0,
                     0, 'f', 1),
            this);
    }
    else
    {
        QToolTip::hideText();
    }
    QWidget::mouseMoveEvent(event);
}

void beamedge::client::InferenceBarWidget::leaveEvent(QEvent *event)
{
    this->hoverIndex_ = -1;
    this->update();
    QToolTip::hideText();
    QWidget::leaveEvent(event);
}
