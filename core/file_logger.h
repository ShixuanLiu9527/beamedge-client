#ifndef BEAMEDGE_CLIENT_FILE_LOGGER_H
#define BEAMEDGE_CLIENT_FILE_LOGGER_H

#include <QString>

namespace beamedge
{
    namespace client
    {
        /** Per-user log file, e.g. %LOCALAPPDATA%/BeamEdge/BeamEdge Client/logs/client.log. */
        QString logFilePath();

        /**
         * @brief Install a Qt message handler that appends to the log file.
         *
         * Logs rotate at 5 MB into client-YYYYMMDD-HHmmss-zzz.log files and
         * only the newest 10 archives are kept. Returns false and sets @p error
         * when the file cannot be opened; the existing handler is left untouched.
         */
        bool initializeFileLogging(QString *error = nullptr);

        /** Restore the default handler and close the log file. */
        void shutdownFileLogging();
    }
}

#endif
