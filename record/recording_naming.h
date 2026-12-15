#ifndef BEAMEDGE_CLIENT_RECORDING_NAMING_H
#define BEAMEDGE_CLIENT_RECORDING_NAMING_H

#include <QString>

namespace beamedge
{
    namespace client
    {
        /** Four-digit task id from the low digits of the Unix timestamp. */
        QString makeTaskId(qint64 unixSeconds);

        /** Highest existing index for task<taskId>_id<index>.ebf/.part plus one. */
        int nextRecordingIndex(const QString &directory, const QString &taskId, int minimumIndex = 1);

        /** Full path <directory>/task<taskId>_id<index>.ebf. */
        QString recordingFilePath(const QString &directory, const QString &taskId, int index);

        /** Highest existing index for task<taskId>_scan<index>.escn/.part plus one. */
        int nextScanRecordingIndex(const QString &directory, const QString &taskId, int minimumIndex = 1);

        /** Full path <directory>/task<taskId>_scan<index>.escn. */
        QString scanRecordingFilePath(const QString &directory, const QString &taskId, int index);
    }
}

#endif
