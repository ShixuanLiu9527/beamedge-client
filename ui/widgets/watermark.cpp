#include "ui/widgets/watermark.h"

#include <QColor>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>

namespace
{
    const QRectF kFilledRect(54.875, 71.125, 130.0, 130.0);
    const QRectF kEmptyRect(67.875, 58.125, 130.0, 130.0);
    constexpr qreal kEmptyStroke = 6.5;
    constexpr qreal kEmblemTop = 54.875;
    constexpr qreal kEmblemBottom = 201.125;
    constexpr qreal kEmblemRatio = (kEmblemBottom - kEmblemTop) / 256.0;
    const QColor kWatermarkColor(190, 205, 220, 28);

    QPainterPath BigLobePath()
    {
        QPainterPath path;
        path.moveTo(130.28, 125.72);
        path.cubicTo(QPointF(119.08, 135.05), QPointF(89.24, 135.51), QPointF(73.28, 151.46));
        path.cubicTo(QPointF(64.65, 160.09), QPointF(64.65, 174.09), QPointF(73.28, 182.72));
        path.cubicTo(QPointF(81.91, 191.35), QPointF(95.91, 191.35), QPointF(104.54, 182.72));
        path.cubicTo(QPointF(120.49, 166.76), QPointF(120.95, 136.92), QPointF(130.28, 125.72));
        path.closeSubpath();
        return path;
    }

    QPainterPath SmallLobePath()
    {
        QPainterPath path;
        path.moveTo(130.28, 125.72);
        path.cubicTo(QPointF(137.89, 119.44), QPointF(158.07, 119.99), QPointF(168.88, 109.18));
        path.cubicTo(QPointF(174.98, 103.09), QPointF(174.98, 93.21), QPointF(168.88, 87.12));
        path.cubicTo(QPointF(162.79, 81.02), QPointF(152.91, 81.02), QPointF(146.82, 87.12));
        path.cubicTo(QPointF(136.01, 97.93), QPointF(136.56, 118.11), QPointF(130.28, 125.72));
        path.closeSubpath();
        return path;
    }

    const QPainterPath &EmblemPath()
    {
        static const QPainterPath path = []()
        {
            QPainterPath shape;
            shape.setFillRule(Qt::OddEvenFill);
            shape.addRect(kFilledRect);
            shape.addPath(BigLobePath());
            shape.addPath(SmallLobePath());
            return shape;
        }();
        return path;
    }

    const QPainterPath &OutlinePath()
    {
        static const QPainterPath path = []()
        {
            QPainterPath outline;
            outline.addRect(kEmptyRect);
            QPainterPathStroker stroker;
            stroker.setWidth(kEmptyStroke);
            stroker.setJoinStyle(Qt::MiterJoin);
            QPainterPath filled;
            filled.addRect(kFilledRect);
            return stroker.createStroke(outline).subtracted(filled);
        }();
        return path;
    }

    void DrawWatermarkCanvas(QPainter &painter, const QRectF &canvas)
    {
        if (canvas.width() <= 0.0 || canvas.height() <= 0.0)
            return;
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.translate(canvas.topLeft());
        painter.scale(canvas.width() / 256.0, canvas.height() / 256.0);
        painter.fillPath(OutlinePath(), kWatermarkColor);
        painter.fillPath(EmblemPath(), kWatermarkColor);
        painter.restore();
    }
}

void beamedge::client::drawEmptyState(QPainter &painter, const QRect &area, const QString &text,
                                   const QColor &textColor)
{
    if (area.width() <= 0 || area.height() <= 0)
        return;
    const int side = qMin(area.width(), area.height());
    if (side < 48)
    {
        painter.setPen(textColor);
        painter.drawText(area, Qt::AlignCenter, text);
        return;
    }

    const QFontMetrics metrics(painter.font());
    const int text_height = metrics.height();
    const int gap = qMax(6, qRound(side * 0.03));
    qreal canvas_side = side * 0.95;
    qreal group_height = kEmblemRatio * canvas_side + gap + text_height;
    if (group_height > area.height())
    {
        const qreal available = area.height() - gap - text_height;
        if (available <= 48.0 * kEmblemRatio)
        {
            painter.setPen(textColor);
            painter.drawText(area, Qt::AlignCenter, text);
            return;
        }
        canvas_side = available / kEmblemRatio;
        group_height = kEmblemRatio * canvas_side + gap + text_height;
    }

    const qreal center_x = area.x() + area.width() / 2.0;
    const qreal center_y = area.y() + area.height() / 2.0;
    const qreal group_top = center_y - group_height / 2.0;
    const qreal emblem_height = kEmblemRatio * canvas_side;
    const qreal canvas_top = group_top - kEmblemTop / 256.0 * canvas_side;
    const qreal canvas_left = center_x - canvas_side / 2.0;
    DrawWatermarkCanvas(painter, QRectF(canvas_left, canvas_top, canvas_side, canvas_side));

    const QRect text_rect(area.x(), qRound(group_top + emblem_height + gap),
                          area.width(), text_height);
    painter.setPen(textColor);
    painter.drawText(text_rect, Qt::AlignCenter, text);
}
