#ifndef BEAMEDGE_CLIENT_EBF_CSV_H
#define BEAMEDGE_CLIENT_EBF_CSV_H

#include <functional>
#include <QString>

namespace beamedge
{
    namespace client
    {
        struct EbfCsvExportResult
        {
            quint64 frames = 0;
            quint64 rows = 0;
            bool truncated = false;
            bool hasFooter = false;
        };

        /**
         * @brief Export a .ebf recording to CSV, one row per BF sample.
         *
         * The progress callback receives processed bytes and total bytes. Returning
         * false cancels the export and removes the partially written file.
         */
        using EbfCsvProgress = std::function<bool(qint64 processedBytes, qint64 totalBytes)>;

        bool exportEbfToCsv(const QString &ebfPath,
                            const QString &csvPath,
                            QString *error = nullptr,
                            const EbfCsvProgress &progress = EbfCsvProgress(),
                            EbfCsvExportResult *result = nullptr);
    }
}

#endif
