#ifndef BEAMEDGE_CLIENT_EBF_FORMAT_H
#define BEAMEDGE_CLIENT_EBF_FORMAT_H

#include <QtGlobal>
#include <QByteArray>
#include <QJsonObject>
#include "core/beam_frame.h"

namespace beamedge
{
    namespace client
    {
        constexpr int EBF_RECORD_HEADER_SIZE = 64;
        constexpr int EBF_FOOTER_SIZE = 48;
        constexpr quint16 EBF_FILE_VERSION = 1;
        constexpr int EBF_DEFAULT_BITS_PER_SAMPLE = 16;
        constexpr quint8 EBF_RECORD_BF = 1;
        constexpr quint8 EBF_RECORD_END = 0xFF;

        /** Statistics stored with one BF record. */
        struct EbfRecordInfo
        {
            qint32 minSample = 0; /* minimum original Q16.16 sample */
            qint32 maxSample = 0; /* maximum original Q16.16 sample */
            float scale = 0.0f;   /* original units per int16 LSB; 0 for int32 data */
        };

        QByteArray makeEbfFileHeader(const QJsonObject &metadata,
                                     int bitsPerSample = EBF_DEFAULT_BITS_PER_SAMPLE);
        QByteArray makeEbfRecord(const BeamFrame &frame,
                                 int bitsPerSample = EBF_DEFAULT_BITS_PER_SAMPLE,
                                 EbfRecordInfo *info = nullptr);
        QByteArray makeEbfFooter(quint64 frameCount,
                                 quint64 payloadBytes,
                                 quint64 endTimestampNs,
                                 qint32 minSample = 0,
                                 qint32 maxSample = 0,
                                 float scale = 0.0f);
    }
}

#endif
