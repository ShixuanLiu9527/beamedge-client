#ifndef BEAMEDGE_CLIENT_VBF_FORMAT_H
#define BEAMEDGE_CLIENT_VBF_FORMAT_H

#include <QtGlobal>
#include <QByteArray>
#include <QJsonObject>
#include "core/beam_frame.h"

namespace beamedge
{
    namespace client
    {
        constexpr int VBF_RECORD_HEADER_SIZE = 64;
        constexpr int VBF_FOOTER_SIZE = 48;
        constexpr quint16 VBF_FILE_VERSION = 1;
        constexpr int VBF_DEFAULT_BITS_PER_SAMPLE = 16;
        constexpr quint8 VBF_RECORD_BF = 1;
        constexpr quint8 VBF_RECORD_END = 0xFF;

        /** Statistics stored with one BF record. */
        struct VbfRecordInfo
        {
            qint32 minSample = 0; /* minimum original Q16.16 sample */
            qint32 maxSample = 0; /* maximum original Q16.16 sample */
            float scale = 0.0f;   /* original units per int16 LSB; 0 for int32 data */
        };

        QByteArray makeVbfFileHeader(const QJsonObject &metadata,
                                     int bitsPerSample = VBF_DEFAULT_BITS_PER_SAMPLE);
        QByteArray makeVbfRecord(const BeamFrame &frame,
                                 int bitsPerSample = VBF_DEFAULT_BITS_PER_SAMPLE,
                                 VbfRecordInfo *info = nullptr);
        QByteArray makeVbfFooter(quint64 frameCount,
                                 quint64 payloadBytes,
                                 quint64 endTimestampNs,
                                 qint32 minSample = 0,
                                 qint32 maxSample = 0,
                                 float scale = 0.0f);
    }
}

#endif
