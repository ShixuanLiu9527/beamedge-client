#include "record/scan_format.h"

#include <cmath>
#include <cstring>
#include <QJsonDocument>

namespace
{
    const QByteArray VSCAN_MAGIC("BEAMSC01", 8);

    void PutU16(QByteArray &bytes, int offset, quint16 value)
    {
        bytes[offset] = static_cast<char>(value & 0xFF);
        bytes[offset + 1] = static_cast<char>((value >> 8) & 0xFF);
    }

    void PutU32(QByteArray &bytes, int offset, quint32 value)
    {
        bytes[offset] = static_cast<char>(value & 0xFF);
        bytes[offset + 1] = static_cast<char>((value >> 8) & 0xFF);
        bytes[offset + 2] = static_cast<char>((value >> 16) & 0xFF);
        bytes[offset + 3] = static_cast<char>((value >> 24) & 0xFF);
    }

    void PutU64(QByteArray &bytes, int offset, quint64 value)
    {
        for (int i = 0; i < 8; i++)
            bytes[offset + i] = static_cast<char>((value >> (8 * i)) & 0xFF);
    }
}

QByteArray beamedge::client::makeScanFileHeader(const QJsonObject &metadata)
{
    QJsonObject header = metadata;
    header["format"] = "BeamEdge-SCAN";
    header["version"] = 1;
    header["sample_format"] = "int32_millidb";
    const QByteArray json = QJsonDocument(header).toJson(QJsonDocument::Compact);
    QByteArray bytes(8 + 2 + 2 + 4 + json.size(), Qt::Uninitialized);
    std::memcpy(bytes.data(), VSCAN_MAGIC.constData(), 8);
    PutU16(bytes, 8, 1);
    PutU16(bytes, 10, 0);
    PutU32(bytes, 12, static_cast<quint32>(json.size()));
    std::memcpy(bytes.data() + 16, json.constData(), static_cast<size_t>(json.size()));
    return bytes;
}

QByteArray beamedge::client::makeScanRecord(const ScanFrame &frame)
{
    const quint32 data_points = static_cast<quint32>(frame.values.size());
    QByteArray bytes(VSCAN_RECORD_HEADER_SIZE + static_cast<int>(data_points) * 4,
                     Qt::Uninitialized);
    bytes[0] = static_cast<char>(VSCAN_RECORD_SCAN);
    bytes[1] = 0;
    PutU16(bytes, 2, 0);
    PutU32(bytes, 4, frame.pointsHalf);
    PutU32(bytes, 8, data_points);
    PutU32(bytes, 12, frame.sampleRateMilliHz);
    PutU32(bytes, 16, static_cast<quint32>(static_cast<qint32>(std::llround(frame.altMinDeg * 1000.0))));
    PutU32(bytes, 20, static_cast<quint32>(static_cast<qint32>(std::llround(frame.minPowerDb * 1000.0))));
    PutU32(bytes, 24, static_cast<quint32>(static_cast<qint32>(std::llround(frame.maxPowerDb * 1000.0))));
    PutU32(bytes, 28, VSCAN_DATA_FORMAT_MILLIDB);
    PutU64(bytes, 32, frame.sequence);
    PutU64(bytes, 40, frame.timestampNs);
    PutU64(bytes, 48, static_cast<quint64>(frame.arrivalMs));

    char *sample_data = bytes.data() + VSCAN_RECORD_HEADER_SIZE;
    for (int i = 0; i < frame.values.size(); i++)
    {
        const quint32 value = static_cast<quint32>(
            static_cast<qint32>(std::llround(frame.powerDbAt(i) * 1000.0)));
        sample_data[i * 4 + 0] = static_cast<char>(value & 0xFF);
        sample_data[i * 4 + 1] = static_cast<char>((value >> 8) & 0xFF);
        sample_data[i * 4 + 2] = static_cast<char>((value >> 16) & 0xFF);
        sample_data[i * 4 + 3] = static_cast<char>((value >> 24) & 0xFF);
    }
    return bytes;
}

QByteArray beamedge::client::makeScanFooter(quint64 frameCount, quint64 payloadBytes, quint64 endTimestampNs)
{
    QByteArray bytes(VSCAN_FOOTER_SIZE, Qt::Uninitialized);
    bytes[0] = static_cast<char>(VSCAN_RECORD_END);
    for (int i = 1; i < 8; i++)
        bytes[i] = 0;
    PutU64(bytes, 8, frameCount);
    PutU64(bytes, 16, payloadBytes);
    PutU64(bytes, 24, endTimestampNs);
    return bytes;
}
