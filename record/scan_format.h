#ifndef BEAMEDGE_CLIENT_SCAN_FORMAT_H
#define BEAMEDGE_CLIENT_SCAN_FORMAT_H

#include <QByteArray>
#include <QJsonObject>
#include <QtGlobal>
#include "core/beam_frame.h"

namespace beamedge
{
    namespace client
    {
        constexpr int VSCAN_RECORD_HEADER_SIZE = 56;
        constexpr int VSCAN_FOOTER_SIZE = 32;
        constexpr quint8 VSCAN_RECORD_SCAN = 1;
        constexpr quint8 VSCAN_RECORD_END = 0xFF;
        constexpr quint32 VSCAN_DATA_FORMAT_MILLIDB = 1;

        QByteArray makeScanFileHeader(const QJsonObject &metadata);
        QByteArray makeScanRecord(const ScanFrame &frame);
        QByteArray makeScanFooter(quint64 frameCount, quint64 payloadBytes, quint64 endTimestampNs);
    }
}

#endif
