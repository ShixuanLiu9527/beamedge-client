#include "ui/widgets/array_geometry_widget.h"

#include <algorithm>
#include <cmath>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include "ui/i18n.h"

namespace
{
    const QColor kBackground(26, 26, 26);
    const QColor kPlotBackground(20, 20, 20);
    const QColor kGrid(62, 62, 62);
    const QColor kAxis(190, 190, 190);
    const QColor kElementA(60, 210, 140);
    const QColor kElementB(102, 168, 232);
    const QColor kElementSelected(255, 159, 67);
    const QColor kOverlay(0, 0, 0, 165);

    double NiceStep(double span)
    {
        if (!(span > 0.0) || !std::isfinite(span))
            return 0.01;
        const double raw = span / 6.0;
        const double power = std::pow(10.0, std::floor(std::log10(raw)));
        const double normalized = raw / power;
        double nice = 1.0;
        if (normalized >= 5.0)
            nice = 5.0;
        else if (normalized >= 2.0)
            nice = 2.0;
        return nice * power;
    }

    int DecimalsForStep(double step)
    {
        if (!(step > 0.0) || !std::isfinite(step))
            return 3;
        return std::clamp(static_cast<int>(std::ceil(-std::log10(step) - 1e-9)), 0, 6);
    }
}

beamedge::client::ArrayGeometryWidget::ArrayGeometryWidget(QWidget *parent)
    : QWidget(parent)
{
    this->setMouseTracking(true);
    this->setMinimumHeight(270);
    this->setFocusPolicy(Qt::NoFocus);
}

void beamedge::client::ArrayGeometryWidget::setElements(
    const QVector<QPointF> &positions, const QStringList &channels)
{
    this->elements_.clear();
    this->elements_.reserve(positions.size());
    for (int i = 0; i < positions.size(); ++i)
    {
        Element element;
        element.x = positions.at(i).x();
        element.y = positions.at(i).y();
        element.channel = i < channels.size() ? channels.at(i).trimmed() : QString();
        this->elements_.push_back(element);
    }
    this->hoverIndex_ = -1;
    this->dragIndex_ = -1;
    this->recomputeRange();
    this->unsetCursor();
    this->update();
}

void beamedge::client::ArrayGeometryWidget::setElementPosition(int index, double x, double y,
                                                               bool recomputeRange)
{
    if (index < 0 || index >= this->elements_.size())
        return;
    Element &element = this->elements_[index];
    element.x = x;
    element.y = y;
    if (recomputeRange)
        this->recomputeRange();
    this->update();
}

void beamedge::client::ArrayGeometryWidget::setElementChannel(int index, const QString &channel)
{
    if (index < 0 || index >= this->elements_.size())
        return;
    this->elements_[index].channel = channel.trimmed();
    this->update();
}

void beamedge::client::ArrayGeometryWidget::recomputeRange()
{
    double max_abs = 0.0;
    for (const Element &element : this->elements_)
        max_abs = std::max(max_abs, std::max(std::abs(element.x), std::abs(element.y)));
    this->range_ = std::max(0.03, max_abs * 1.25 + 0.005);
}

QRectF beamedge::client::ArrayGeometryWidget::plotRect() const
{
    const QRectF full(this->rect());
    const double left = 46.0;
    const double right = 16.0;
    const double top = 16.0;
    const double bottom = 32.0;
    const double side = std::max(40.0, std::min(full.width() - left - right,
                                                full.height() - top - bottom));
    const double x = full.left() + left + (full.width() - left - right - side) / 2.0;
    const double y = full.top() + top + (full.height() - top - bottom - side) / 2.0;
    return QRectF(x, y, side, side);
}

double beamedge::client::ArrayGeometryWidget::elementRadius() const
{
    const double side = std::min(this->plotRect().width(), this->plotRect().height());
    return std::clamp(side * 0.027, 8.0, 12.0);
}

QPointF beamedge::client::ArrayGeometryWidget::dataToScreen(double x, double y) const
{
    const QRectF plot = this->plotRect();
    const double scale = plot.width() / (2.0 * this->range_);
    return QPointF(plot.center().x() + x * scale,
                   plot.center().y() - y * scale);
}

bool beamedge::client::ArrayGeometryWidget::screenToData(const QPointF &screen,
                                                         double *x, double *y) const
{
    const QRectF plot = this->plotRect();
    if (!plot.contains(screen) || plot.width() <= 0.0)
        return false;
    const double scale = plot.width() / (2.0 * this->range_);
    if (x != nullptr)
        *x = (screen.x() - plot.center().x()) / scale;
    if (y != nullptr)
        *y = (plot.center().y() - screen.y()) / scale;
    return true;
}

int beamedge::client::ArrayGeometryWidget::hitTest(const QPointF &screen) const
{
    const double radius = this->elementRadius() + 3.0;
    int best = -1;
    double best_distance = radius * radius;
    for (int i = 0; i < this->elements_.size(); ++i)
    {
        const QPointF point = this->dataToScreen(this->elements_.at(i).x,
                                                 this->elements_.at(i).y);
        const double dx = point.x() - screen.x();
        const double dy = point.y() - screen.y();
        const double distance = dx * dx + dy * dy;
        if (distance <= best_distance)
        {
            best_distance = distance;
            best = i;
        }
    }
    return best;
}

QString beamedge::client::ArrayGeometryWidget::elementLabel(int index) const
{
    if (index < 0 || index >= this->elements_.size())
        return QString();
    const Element &element = this->elements_.at(index);
    return element.channel.isEmpty() ? QString::number(index + 1) : element.channel;
}

void beamedge::client::ArrayGeometryWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPainterPath background_path;
    background_path.addRoundedRect(QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    painter.fillPath(background_path, kBackground);

    const QRectF plot = this->plotRect();
    painter.fillRect(plot, kPlotBackground);

    const double step = NiceStep(this->range_ * 2.0);
    const int decimals = DecimalsForStep(step);
    QFont small_font = this->font();
    small_font.setPixelSize(10);
    painter.setFont(small_font);
    const QFontMetrics metrics(small_font);

    painter.setPen(QPen(QColor(52, 52, 52), 1.0));
    painter.drawRect(plot);

    const int tick_count = static_cast<int>(std::floor(this->range_ / step + 1e-9));
    for (int tick = -tick_count; tick <= tick_count; ++tick)
    {
        const double value = tick * step;
        const QPointF x_point = this->dataToScreen(value, 0.0);
        painter.setPen(QPen(tick == 0 ? QColor(96, 96, 96) : kGrid, 1.0));
        painter.drawLine(QPointF(x_point.x(), plot.top()),
                         QPointF(x_point.x(), plot.bottom()));
        const QPointF y_point = this->dataToScreen(0.0, value);
        painter.drawLine(QPointF(plot.left(), y_point.y()),
                         QPointF(plot.right(), y_point.y()));
        painter.setPen(kAxis);
        const QString label = QString::number(value, 'f', decimals);
        const int text_width = metrics.horizontalAdvance(label);
        painter.drawText(QRectF(x_point.x() - text_width / 2.0 - 2.0,
                                plot.bottom() + 4.0, text_width + 4.0, 16.0),
                         Qt::AlignHCenter | Qt::AlignTop, label);
        painter.drawText(QRectF(plot.left() - text_width - 8.0,
                                y_point.y() - 8.0, text_width + 4.0, 16.0),
                         Qt::AlignRight | Qt::AlignVCenter, label);
    }

    painter.setPen(kAxis);
    painter.drawText(QRectF(plot.left(), plot.top() - 15.0, 80.0, 14.0),
                     Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("y / m"));
    painter.drawText(QRectF(plot.right() - 52.0, plot.bottom() + 16.0, 52.0, 14.0),
                     Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("x / m"));

    if (this->elements_.isEmpty())
    {
        painter.setPen(kAxis);
        painter.drawText(plot, Qt::AlignCenter, I18N("没有阵元数据"));
        return;
    }

    const double radius = this->elementRadius();
    for (int i = 0; i < this->elements_.size(); ++i)
    {
        const Element &element = this->elements_.at(i);
        const QPointF point = this->dataToScreen(element.x, element.y);
        const bool is_a = !element.channel.isEmpty() &&
                          element.channel.startsWith(QLatin1Char('A'), Qt::CaseInsensitive);
        const bool is_b = !element.channel.isEmpty() &&
                          element.channel.startsWith(QLatin1Char('B'), Qt::CaseInsensitive);
        const QColor accent = is_b ? kElementB : kElementA;
        const bool selected = i == this->dragIndex_;
        const bool hovered = i == this->hoverIndex_;
        QColor fill = is_b ? QColor(33, 58, 86) : QColor(30, 68, 53);
        if (selected)
            fill = fill.lighter(145);
        else if (hovered)
            fill = fill.lighter(120);
        painter.setBrush(fill);
        painter.setPen(QPen(selected ? kElementSelected : accent,
                            selected ? 2.2 : (is_a || is_b ? 1.6 : 1.2)));
        painter.drawEllipse(point, radius, radius);

        QFont label_font = this->font();
        label_font.setPixelSize(radius >= 10.0 ? 10 : 9);
        label_font.setBold(selected);
        painter.setFont(label_font);
        painter.setPen(QColor(240, 240, 240));
        painter.drawText(QRectF(point.x() - radius - 2.0, point.y() - radius,
                                (radius + 2.0) * 2.0, radius * 2.0),
                         Qt::AlignCenter, this->elementLabel(i));
    }
    painter.setFont(small_font);

    const int info_index = this->dragIndex_ >= 0 ? this->dragIndex_
                                                 : this->hoverIndex_;
    if (info_index >= 0 && info_index < this->elements_.size())
    {
        const Element &element = this->elements_.at(info_index);
        const QString text = QStringLiteral("#%1 %2  x=%3 m  y=%4 m")
                                 .arg(info_index + 1)
                                 .arg(this->elementLabel(info_index))
                                 .arg(element.x, 0, 'f', 4)
                                 .arg(element.y, 0, 'f', 4);
        const int width = metrics.horizontalAdvance(text) + 16;
        const QRectF rect(plot.right() - width - 6.0, plot.top() + 6.0, width, 20.0);
        QPainterPath path;
        path.addRoundedRect(rect, 4.0, 4.0);
        painter.fillPath(path, kOverlay);
        painter.setPen(QColor(235, 235, 235));
        painter.drawText(rect, Qt::AlignCenter, text);
    }
    else
    {
        const QString hint = I18N("在图上拖动阵元可修改 X/Y 位置");
        painter.setPen(QColor(160, 160, 160));
        painter.drawText(QRectF(plot.left() + 8.0, plot.top() + 6.0,
                                plot.width() - 16.0, 18.0),
                         Qt::AlignLeft | Qt::AlignVCenter, hint);
    }
}

void beamedge::client::ArrayGeometryWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
    {
        QWidget::mousePressEvent(event);
        return;
    }
    const int index = this->hitTest(event->position());
    if (index < 0)
    {
        QWidget::mousePressEvent(event);
        return;
    }
    double data_x = 0.0;
    double data_y = 0.0;
    if (!this->screenToData(event->position(), &data_x, &data_y))
        return;
    this->dragIndex_ = index;
    this->hoverIndex_ = index;
    this->dragOffsetX_ = this->elements_.at(index).x - data_x;
    this->dragOffsetY_ = this->elements_.at(index).y - data_y;
    this->setCursor(Qt::ClosedHandCursor);
    this->update();
    event->accept();
}

void beamedge::client::ArrayGeometryWidget::mouseMoveEvent(QMouseEvent *event)
{
    double data_x = 0.0;
    double data_y = 0.0;
    if (this->dragIndex_ >= 0 && this->dragIndex_ < this->elements_.size())
    {
        if (!this->screenToData(event->position(), &data_x, &data_y))
        {
            const QRectF plot = this->plotRect();
            const QPointF clamped(std::clamp(event->position().x(), plot.left(), plot.right()),
                                  std::clamp(event->position().y(), plot.top(), plot.bottom()));
            this->screenToData(clamped, &data_x, &data_y);
        }
        const double x = std::clamp(data_x + this->dragOffsetX_, -this->range_, this->range_);
        const double y = std::clamp(data_y + this->dragOffsetY_, -this->range_, this->range_);
        Element &element = this->elements_[this->dragIndex_];
        element.x = x;
        element.y = y;
        emit this->elementPositionChanged(this->dragIndex_, x, y);
        this->update();
        event->accept();
        return;
    }
    const int hover = this->hitTest(event->position());
    if (hover != this->hoverIndex_)
    {
        this->hoverIndex_ = hover;
        if (hover >= 0)
            this->setCursor(Qt::OpenHandCursor);
        else
            this->unsetCursor();
        this->update();
    }
    QWidget::mouseMoveEvent(event);
}

void beamedge::client::ArrayGeometryWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && this->dragIndex_ >= 0)
    {
        this->dragIndex_ = -1;
        this->setCursor(this->hoverIndex_ >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
        this->update();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void beamedge::client::ArrayGeometryWidget::leaveEvent(QEvent *event)
{
    if (this->dragIndex_ < 0)
    {
        this->hoverIndex_ = -1;
        this->unsetCursor();
        this->update();
    }
    QWidget::leaveEvent(event);
}
