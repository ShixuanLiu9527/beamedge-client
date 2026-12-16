#ifndef BEAMEDGE_CLIENT_APP_ICON_H
#define BEAMEDGE_CLIENT_APP_ICON_H

#include <QColor>
#include <QIcon>
#include <QString>

namespace beamedge
{
    namespace client
    {
        /** Renders the vector application icon at several pixmap sizes. */
        QIcon makeAppIcon();

        /** Renders an action SVG, replacing `currentColor` with the given color. */
        QIcon makeSvgIcon(const QString &resourcePath, const QColor &color, int size = 16);
    }
}

#endif
