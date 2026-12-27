#include "record/scan_csv.h"

#include <QSaveFile>
#include "core/fibonacci.h"

bool beamedge::client::exportScanFrameToCsv(const ScanFrame &frame,
                                         const QString &csvPath,
                                         QString *error)
{
    if (error != nullptr)
        error->clear();

    const QVector<GridPoint> grid = fibonacciGrid(static_cast<int>(frame.pointsHalf), frame.altMinDeg);
    if (grid.isEmpty() ||
        grid.size() != frame.values.size() ||
        frame.dataPoints != static_cast<quint32>(frame.values.size()))
    {
        if (error != nullptr)
            *error = QStringLiteral("Scan grid does not match data point count; cannot export CSV");
        return false;
    }

    QSaveFile file(csvPath);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to write %1: %2").arg(csvPath, file.errorString());
        return false;
    }

    QByteArray block;
    block.reserve(64 * 1024);
    block += "alt,az,spl_db\n";
    for (int i = 0; i < grid.size(); ++i)
    {
        block += QByteArray::number(grid[i].alt, 'f', 6);
        block += ',';
        block += QByteArray::number(grid[i].az, 'f', 6);
        block += ',';
        block += QByteArray::number(frame.splDbAt(i), 'f', 3);
        block += '\n';
    }

    if (file.write(block) != block.size())
    {
        const QString message = file.errorString();
        file.cancelWriting();
        if (error != nullptr)
            *error = QStringLiteral("Failed to write CSV: %1").arg(message);
        return false;
    }
    if (!file.commit())
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to save CSV: %1").arg(file.errorString());
        return false;
    }
    return true;
}
