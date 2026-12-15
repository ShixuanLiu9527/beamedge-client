#ifndef BEAMEDGE_CLIENT_WATERMARK_H
#define BEAMEDGE_CLIENT_WATERMARK_H

#include <QColor>
#include <QRect>
#include <QString>

class QPainter;

namespace beamedge
{
    namespace client
    {
        void drawEmptyState(QPainter &painter, const QRect &area, const QString &text,
                            const QColor &textColor);
    }
}

#endif
