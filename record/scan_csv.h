#ifndef BEAMEDGE_CLIENT_SCAN_CSV_H
#define BEAMEDGE_CLIENT_SCAN_CSV_H

#include <QString>
#include "core/beam_frame.h"

namespace beamedge
{
    namespace client
    {
        /**
         * @brief Export one scan frame as exactly three CSV columns:
         *        alt_deg, az_deg, power_db.
         */
        bool exportScanFrameToCsv(const ScanFrame &frame,
                                  const QString &csvPath,
                                  QString *error = nullptr);
    }
}

#endif
