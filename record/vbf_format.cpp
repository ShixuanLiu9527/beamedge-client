#include "record/vbf_format.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <QJsonDocument>

namespace
{
    const QByteArray VBF_MAGIC("BEAMBF01", 8);
    constexpr int INT16_SYMMETRIC_MAX = 32767;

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

    void PutF32(QByteArray &bytes, int offset, float value)
    {
        quint32 bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        PutU32(bytes, offset, bits);
    }

    int NormalizeBits(int bitsPerSample)
    {
        return bitsPerSample == 32 ? 32 : 16;
    }
}

QByteArray beamedge::client::makeVbfFileHeader(const QJsonObject &metadata, int bitsPerSample)
{
    const int bits = NormalizeBits(bitsPerSample);
    QJsonObject header = metadata;
    header["format"] = "BeamEdge-BF";
    header["version"] = VBF_FILE_VERSION;
    header["bits_per_sample"] = bits;
    if (bits == 16)
    {
        header["sample_format"] = "int16_symmetric";
        header["quantization"] = "symmetric_per_record";
    }
    else
    {
        header["sample_format"] = "int32_q16.16";
        header["quantization"] = "none";
    }
    const QByteArray json = QJsonDocument(header).toJson(QJsonDocument::Compact);
    QByteArray bytes(8 + 2 + 2 + 4 + json.size(), Qt::Uninitialized);
    std::memcpy(bytes.data(), VBF_MAGIC.constData(), 8);
    PutU16(bytes, 8, VBF_FILE_VERSION);
    PutU16(bytes, 10, 0);
    PutU32(bytes, 12, static_cast<quint32>(json.size()));
    std::memcpy(bytes.data() + 16, json.constData(), static_cast<size_t>(json.size()));
    return bytes;
}

QByteArray beamedge::client::makeVbfRecord(const BeamFrame &frame, int bitsPerSample,
                                        VbfRecordInfo *info)
{
    const int bits = NormalizeBits(bitsPerSample);
    const int bytes_per_sample = bits / 8;
    const quint32 sample_count = static_cast<quint32>(frame.samples.size());
    const quint32 payload_bytes = sample_count * static_cast<quint32>(bytes_per_sample);

    qint32 min_sample = 0;
    qint32 max_sample = 0;
    qint64 max_abs = 0;
    if (!frame.samples.isEmpty())
    {
        min_sample = frame.samples.front();
        max_sample = frame.samples.front();
        for (const qint32 sample : frame.samples)
        {
            min_sample = std::min(min_sample, sample);
            max_sample = std::max(max_sample, sample);
        }
        max_abs = std::max<qint64>(
            std::llabs(static_cast<qint64>(min_sample)),
            std::llabs(static_cast<qint64>(max_sample)));
    }
    const float scale = (bits == 16 && max_abs > 0)
                            ? static_cast<float>(static_cast<double>(max_abs) /
                                                 INT16_SYMMETRIC_MAX)
                            : 0.0f;

    QByteArray bytes(VBF_RECORD_HEADER_SIZE + static_cast<int>(payload_bytes),
                     Qt::Uninitialized);
    bytes[0] = static_cast<char>(VBF_RECORD_BF);
    bytes[1] = frame.inferenceValid ? 1 : 0;
    PutU16(bytes, 2, 0);
    PutU32(bytes, 4, sample_count);
    PutU32(bytes, 8, static_cast<quint32>(frame.inferenceIdentity));
    PutU32(bytes, 12, payload_bytes);
    PutU64(bytes, 16, frame.sequence);
    PutU64(bytes, 24, frame.timestampNs);
    PutU32(bytes, 32, frame.sampleRateMilliHz);
    PutU32(bytes, 36, 0);
    PutU64(bytes, 40, static_cast<quint64>(frame.arrivalMs));
    PutU32(bytes, 48, static_cast<quint32>(min_sample));
    PutU32(bytes, 52, static_cast<quint32>(max_sample));
    PutF32(bytes, 56, scale);
    PutU32(bytes, 60, 0);

    char *sample_data = bytes.data() + VBF_RECORD_HEADER_SIZE;
    const double divisor = (bits == 16 && scale > 0.0f)
                               ? static_cast<double>(scale)
                               : 1.0;
    for (int i = 0; i < frame.samples.size(); i++)
    {
        const qint32 sample = frame.samples[i];
        if (bits == 16)
        {
            long long quantized = std::llround(static_cast<double>(sample) / divisor);
            quantized = std::max<long long>(-INT16_SYMMETRIC_MAX,
                                            std::min<long long>(INT16_SYMMETRIC_MAX, quantized));
            const quint16 value = static_cast<quint16>(static_cast<qint16>(quantized));
            sample_data[i * 2 + 0] = static_cast<char>(value & 0xFF);
            sample_data[i * 2 + 1] = static_cast<char>((value >> 8) & 0xFF);
        }
        else
        {
            const quint32 value = static_cast<quint32>(sample);
            sample_data[i * 4 + 0] = static_cast<char>(value & 0xFF);
            sample_data[i * 4 + 1] = static_cast<char>((value >> 8) & 0xFF);
            sample_data[i * 4 + 2] = static_cast<char>((value >> 16) & 0xFF);
            sample_data[i * 4 + 3] = static_cast<char>((value >> 24) & 0xFF);
        }
    }

    if (info != nullptr)
    {
        info->minSample = min_sample;
        info->maxSample = max_sample;
        info->scale = scale;
    }
    return bytes;
}

QByteArray beamedge::client::makeVbfFooter(quint64 frameCount, quint64 payloadBytes,
                                        quint64 endTimestampNs, qint32 minSample,
                                        qint32 maxSample, float scale)
{
    QByteArray bytes(VBF_FOOTER_SIZE, '\0');
    bytes[0] = static_cast<char>(VBF_RECORD_END);
    PutU64(bytes, 8, frameCount);
    PutU64(bytes, 16, payloadBytes);
    PutU64(bytes, 24, endTimestampNs);
    PutU32(bytes, 32, static_cast<quint32>(minSample));
    PutU32(bytes, 36, static_cast<quint32>(maxSample));
    PutF32(bytes, 40, scale);
    PutU32(bytes, 44, 0);
    return bytes;
}
