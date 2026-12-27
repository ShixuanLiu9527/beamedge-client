#include "ui/widgets/toggle_switch.h"

#include <algorithm>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include "ui/theme.h"

namespace
{
    // Edge-style switch proportions (track width : height) used as the base
    // design size before scaling to the current text glyph height.
    constexpr double kToggleBaseWidth = 55.0;
    constexpr double kToggleBaseHeight = 31.0;

    int VisualTextHeight(const QFontMetrics &metrics)
    {
        const int glyph_height =
            metrics.tightBoundingRect(QStringLiteral("中Ag")).height();
        return std::max(10, glyph_height > 0 ? glyph_height
                                             : metrics.capHeight());
    }
}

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
    const QFontMetrics metrics = this->fontMetrics();
    const int text_height = VisualTextHeight(metrics);
    const int width = qRound(static_cast<double>(text_height) *
                             kToggleBaseWidth / kToggleBaseHeight);
    // Reserve the full text line height so layouts align the switch with labels.
    return QSize(width, std::max(metrics.height(), text_height));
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
    const qreal scale = VisualTextHeight(this->fontMetrics()) /
                        kToggleBaseHeight;
    const qreal width = kToggleBaseWidth * scale;
    const qreal height = kToggleBaseHeight * scale;
    const QRectF scaled((this->width() - width) / 2.0,
                        (this->height() - height) / 2.0,
                        width, height);
    const qreal inset = 0.5 * scale;
    return scaled.adjusted(inset, inset, -inset, -inset);
}

void beamedge::client::ToggleSwitch::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF track = this->trackRect();
    const bool dark = beamedge::client::darkTheme();
    const QColor off = dark ? QColor(118, 121, 125) : QColor(131, 135, 139);
    const QColor on = dark ? QColor(168, 171, 175) : QColor(80, 84, 88);
    QColor track_color(
        static_cast<int>(off.red() + (on.red() - off.red()) * this->position_),
        static_cast<int>(off.green() + (on.green() - off.green()) * this->position_),
        static_cast<int>(off.blue() + (on.blue() - off.blue()) * this->position_));
    if (!this->isEnabled())
        track_color.setAlpha(120);

    QPainterPath background;
    background.addRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
    painter.fillPath(background, track_color);

    const double scale = track.height() / (kToggleBaseHeight - 1.0);
    const double radius = track.height() / 2.0 - 1.0 * scale;
    const double inset = 1.0 * scale;
    const double start = track.left() + radius + inset;
    const double end = track.right() - radius - inset;
    const double center_x = start + (end - start) * this->position_;
    painter.setPen(Qt::NoPen);
    painter.setBrush(this->isEnabled() ? QColor(242, 243, 243) : QColor(190, 192, 195));
    painter.drawEllipse(QPointF(center_x, track.center().y()), radius, radius);
}
