#include "ui/app_icon.h"

#include <algorithm>
#include <QFile>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

QIcon beamedge::client::makeAppIcon()
{
    QSvgRenderer renderer(QStringLiteral(":/icons/app_icon.svg"));
    QIcon icon;
    if (!renderer.isValid())
        return icon;

    const int sizes[] = {16, 24, 32, 48, 64, 128, 256, 512};
    for (const int size : sizes)
    {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&painter, QRectF(0.0, 0.0, size, size));
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

QIcon beamedge::client::makeSvgIcon(const QString &resourcePath, const QColor &color, int size)
{
    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly))
        return QIcon();
    QByteArray svg = file.readAll();
    svg.replace("viewBox=\"0 0 16 16\"", "viewBox=\"0 -1 16 16\"");
    const QByteArray color_name = color.name(QColor::HexRgb).toUtf8();
    svg.replace("currentColor", color_name);
    QSvgRenderer renderer(svg);
    if (!renderer.isValid())
        return QIcon();

    QIcon icon;
    const int base = std::max(8, size);
    for (const int factor : {1, 2, 3})
    {
        const int pixels = base * factor;
        QPixmap pixmap(pixels, pixels);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&painter, QRectF(0.0, 0.0, pixels, pixels));
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}
