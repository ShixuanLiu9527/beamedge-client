#include "ui/widgets/toggle_switch.h"

#include <algorithm>
#include <QPainter>
#include <QPainterPath>

beamedge::client::ToggleSwitch::ToggleSwitch(QWidget *parent)
    : QAbstractButton(parent)
{
    this->setCheckable(true);
    this->setCursor(Qt::PointingHandCursor);
    this->setFocusPolicy(Qt::NoFocus);
    this->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    this->animation_ = new QPropertyAnimation(this, "position", this);
    this->animation_->setDuration(140);
    this->animation_->setEasingCurve(QEasingCurve::InOutQuad);
    connect(this, &QAbstractButton::toggled, this, [this](bool checked)
            {
                this->animation_->stop();
                this->animation_->setStartValue(this->position_);
                this->animation_->setEndValue(checked ? 1.0 : 0.0);
                this->animation_->start();
            });
}

QSize beamedge::client::ToggleSwitch::sizeHint() const
{
    return QSize(42, 24);
}

void beamedge::client::ToggleSwitch::setPosition(qreal position)
{
    this->position_ = std::max<qreal>(0.0, std::min<qreal>(1.0, position));
    this->update();
}

QRectF beamedge::client::ToggleSwitch::trackRect() const
{
    return QRectF(this->rect()).adjusted(2.0, 4.0, -2.0, -4.0);
}

void beamedge::client::ToggleSwitch::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF track = this->trackRect();
    const QColor off(96, 108, 120);
    const QColor on(87, 123, 158);
    QColor track_color(
        static_cast<int>(off.red() + (on.red() - off.red()) * this->position_),
        static_cast<int>(off.green() + (on.green() - off.green()) * this->position_),
        static_cast<int>(off.blue() + (on.blue() - off.blue()) * this->position_));
    if (!this->isEnabled())
        track_color.setAlpha(120);

    QPainterPath background;
    background.addRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
    painter.fillPath(background, track_color);

    const double radius = track.height() / 2.0 - 2.0;
    const double start = track.left() + radius + 2.0;
    const double end = track.right() - radius - 2.0;
    const double center_x = start + (end - start) * this->position_;
    painter.setPen(QPen(QColor(255, 255, 255, 210), 1.0));
    painter.setBrush(this->isEnabled() ? QColor(245, 248, 251) : QColor(190, 198, 206));
    painter.drawEllipse(QPointF(center_x, track.center().y()), radius, radius);
}
