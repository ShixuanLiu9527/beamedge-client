#ifndef BEAMEDGE_CLIENT_FILE_HASH_H
#define BEAMEDGE_CLIENT_FILE_HASH_H

#include <QtGlobal>
#include <QString>

namespace beamedge
{
    namespace client
    {
        /** Compute the lowercase SHA-256 and byte size of a file. */
        bool computeFileSha256(const QString &path,
                               QString *sha256,
                               qint64 *sizeBytes = nullptr,
                               QString *error = nullptr);
    }
}

#endif
