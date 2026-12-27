#include "ui/widgets/toggle_switch.h"

#include <algorithm>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include "ui/theme.h"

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
    return QSize(46, 28);
}

void beamedge::client::ToggleSwitch::setPosition(qreal position)
{
    this->position_ = std::max<qreal>(0.0, std::min<qreal>(1.0, position));
    this->update();
}

void beamedge::client::ToggleSwitch::setCheckedImmediately(bool checked)
{
    QSignalBlocker blocker(this);
    this->setChecked(checked);
    if (this->animation_ != nullptr)
        this->animation_->stop();
    this->setPosition(checked ? 1.0 : 0.0);
}

QRectF beamedge::client::ToggleSwitch::trackRect() const
{
    return QRectF(this->rect()).adjusted(1.5, 2.0, -1.5, -2.0);
}

void beamedge::client::ToggleSwitch::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF track = this->trackRect();
    const bool dark = beamedge::client::darkTheme();
    const QColor off = dark ? QColor(95, 95, 95) : QColor(185, 185, 185);
    const QColor on = dark ? QColor(170, 170, 170) : QColor(90, 90, 90);
    QColor track_color(
        static_cast<int>(off.red() + (on.red() - off.red()) * this->position_),
        static_cast<int>(off.green() + (on.green() - off.green()) * this->position_),
        static_cast<int>(off.blue() + (on.blue() - off.blue()) * this->position_));
    if (!this->isEnabled())
        track_color.setAlpha(120);

    QPainterPath background;
    background.addRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
    painter.fillPath(background, track_color);

    const double radius = track.height() / 2.0 - 1.5;
    const double start = track.left() + radius + 1.5;
    const double end = track.right() - radius - 1.5;
    const double center_x = start + (end - start) * this->position_;
    painter.setPen(QPen(QColor(255, 255, 255, 210), 1.0));
    painter.setBrush(this->isEnabled() ? QColor(245, 245, 245) : QColor(190, 190, 190));
    painter.drawEllipse(QPointF(center_x, track.center().y()), radius, radius);
}
