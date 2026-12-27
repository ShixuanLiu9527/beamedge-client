#include "record/ebf_reader.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <QJsonDocument>
#include <QJsonParseError>

namespace
{
    quint16 GetU16(const QByteArray &bytes, int offset)
    {
        return static_cast<quint16>(static_cast<quint8>(bytes.at(offset))) |
               static_cast<quint16>(static_cast<quint8>(bytes.at(offset + 1)) << 8);
    }

    quint32 GetU32(const QByteArray &bytes, int offset)
    {
        quint32 value = 0;
        for (int i = 0; i < 4; i++)
            value |= static_cast<quint32>(static_cast<quint8>(bytes.at(offset + i))) << (8 * i);
        return value;
    }

    quint64 GetU64(const QByteArray &bytes, int offset)
    {
        quint64 value = 0;
        for (int i = 0; i < 8; i++)
            value |= static_cast<quint64>(static_cast<quint8>(bytes.at(offset + i))) << (8 * i);
        return value;
    }

    float GetF32(const QByteArray &bytes, int offset)
    {
        const quint32 bits = GetU32(bytes, offset);
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

beamedge::client::EbfReader::~EbfReader()
{
    this->close();
}

bool beamedge::client::EbfReader::open(const QString &path, QString *error)
{
    this->close();
    this->file_.setFileName(path);
    if (!this->file_.open(QIODevice::ReadOnly))
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to open %1: %2").arg(path, this->file_.errorString());
        return false;
    }

    const auto fail = [this, error](const QString &message)
    {
        if (error != nullptr)
            *error = message;
        this->file_.close();
        return false;
    };

    const QByteArray prefix = this->file_.read(16);
    if (prefix.size() != 16)
        return fail(QStringLiteral("Incomplete file header"));
    if (prefix.left(8) != QByteArrayLiteral("BEAMBF01"))
        return fail(QStringLiteral("Not a BeamEdge .ebf file"));

    const quint16 version = GetU16(prefix, 8);
    if (version != EBF_FILE_VERSION)
        return fail(QStringLiteral("Unsupported .ebf version: %1").arg(version));

    const quint32 json_bytes = GetU32(prefix, 12);
    if (json_bytes == 0 || json_bytes > 4u * 1024u * 1024u)
        return fail(QStringLiteral("Invalid metadata length"));

    const QByteArray json = this->file_.read(json_bytes);
    if (json.size() != static_cast<int>(json_bytes))
        return fail(QStringLiteral("Incomplete metadata"));

    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
        return fail(QStringLiteral("Invalid metadata JSON: %1").arg(parse_error.errorString()));

    this->metadata_ = document.object();
    this->version_ = version;
    int bits = 0;
    const QJsonValue bits_value = this->metadata_.value(QStringLiteral("bits_per_sample"));
    if (bits_value.isDouble())
    {
        bits = bits_value.toInt();
    }
    else if (bits_value.isString())
    {
        bool bits_ok = false;
        bits = bits_value.toString().toInt(&bits_ok);
        if (!bits_ok)
            bits = 0;
    }
    if (bits == 0)
    {
        const QString format =
            this->metadata_.value(QStringLiteral("sample_format")).toString();
        bits = format.startsWith(QStringLiteral("int16")) ? 16 : 32;
    }
    if (bits != 16 && bits != 32)
        return fail(QStringLiteral("Unsupported sample bit depth: %1").arg(bits));
    this->bitsPerSample_ = bits;
    this->path_ = path;
    this->fileSize_ = this->file_.size();
    this->statistics_ = EbfStatistics();
    this->statistics_.bitsPerSample = this->bitsPerSample_;
    this->open_ = true;
    this->ended_ = false;
    if (error != nullptr)
        error->clear();
    return true;
}

void beamedge::client::EbfReader::close()
{
    this->file_.close();
    this->metadata_ = QJsonObject();
    this->path_.clear();
    this->fileSize_ = 0;
    this->version_ = EBF_FILE_VERSION;
    this->bitsPerSample_ = 32;
    this->open_ = false;
    this->ended_ = false;
    this->statistics_ = EbfStatistics();
}

qint64 beamedge::client::EbfReader::position() const
{
    return this->open_ ? this->file_.pos() : 0;
}

beamedge::client::EbfReader::Result beamedge::client::EbfReader::next(BeamFrame *frame, QString *error)
{
    if (error != nullptr)
        error->clear();
    if (frame != nullptr)
        *frame = BeamFrame();
    if (!this->open_ || this->ended_)
        return Result::End;

    const auto fail = [this, error](const QString &message)
    {
        this->ended_ = true;
        if (error != nullptr)
            *error = message;
        return Result::Error;
    };
    const auto truncate = [this]()
    {
        this->statistics_.truncated = true;
        this->ended_ = true;
        return Result::End;
    };

    const QByteArray type_bytes = this->file_.read(1);
    if (type_bytes.isEmpty())
    {
        if (this->file_.error() != QFileDevice::NoError)
            return fail(this->file_.errorString());
        this->ended_ = true;
        return Result::End;
    }

    const quint8 type = static_cast<quint8>(type_bytes.at(0));
    if (type == EBF_RECORD_END)
    {
        const QByteArray rest = this->file_.read(EBF_FOOTER_SIZE - 1);
        this->ended_ = true;
        if (rest.size() != EBF_FOOTER_SIZE - 1)
        {
            this->statistics_.truncated = true;
            return Result::End;
        }
        const QByteArray footer = type_bytes + rest;
        this->statistics_.hasFooter = true;
        this->statistics_.hasQuantizationStats = true;
        this->statistics_.minSample = static_cast<qint32>(GetU32(footer, 32));
        this->statistics_.maxSample = static_cast<qint32>(GetU32(footer, 36));
        this->statistics_.quantizationScale = static_cast<double>(GetF32(footer, 40));
        return Result::End;
    }

    if (type != EBF_RECORD_BF)
        return fail(QStringLiteral("Unknown record type %1 (offset %2)")
                        .arg(type)
                        .arg(this->file_.pos() - 1));

    const QByteArray rest = this->file_.read(EBF_RECORD_HEADER_SIZE - 1);
    if (rest.size() != EBF_RECORD_HEADER_SIZE - 1)
        return truncate();
    const QByteArray header = type_bytes + rest;

    const quint32 sample_count = GetU32(header, 4);
    const quint64 payload_bytes = GetU32(header, 12);
    const int bytes_per_sample = this->bitsPerSample_ / 8;
    if (sample_count > 16u * 1024u * 1024u ||
        payload_bytes != static_cast<quint64>(sample_count) * bytes_per_sample)
    {
        return fail(QStringLiteral("Invalid BF record length (offset %1)")
                        .arg(this->file_.pos() - EBF_RECORD_HEADER_SIZE));
    }

    const QByteArray payload = this->file_.read(static_cast<qint64>(payload_bytes));
    if (static_cast<quint64>(payload.size()) != payload_bytes)
        return truncate();

    if (frame != nullptr)
    {
        frame->sequence = static_cast<quint32>(GetU64(header, 16));
        frame->timestampNs = GetU64(header, 24);
        frame->sampleRateMilliHz = GetU32(header, 32);
        frame->inferenceIdentity = static_cast<qint32>(GetU32(header, 8));
        frame->inferenceValid = (static_cast<quint8>(header.at(1)) & 0x01u) != 0;
        frame->arrivalMs = static_cast<qint64>(GetU64(header, 40));
        frame->samples.resize(static_cast<int>(sample_count));
        if (this->bitsPerSample_ == 16)
        {
            const double scale = static_cast<double>(GetF32(header, 56));
            for (quint32 i = 0; i < sample_count; ++i)
            {
                const qint16 quantized = static_cast<qint16>(
                    GetU16(payload, static_cast<int>(i) * 2));
                qint64 raw = 0;
                if (scale > 0.0)
                    raw = std::llround(static_cast<double>(quantized) * scale);
                raw = std::max<qint64>(std::numeric_limits<qint32>::min(),
                                       std::min<qint64>(std::numeric_limits<qint32>::max(), raw));
                frame->samples[static_cast<int>(i)] = static_cast<qint32>(raw);
            }
        }
        else
        {
            for (quint32 i = 0; i < sample_count; ++i)
            {
                frame->samples[static_cast<int>(i)] =
                    static_cast<qint32>(GetU32(payload, static_cast<int>(i) * 4));
            }
        }
    }

    ++this->statistics_.frameCount;
    this->statistics_.sampleCount += sample_count;
    this->statistics_.payloadBytes += payload_bytes;
    return Result::Frame;
}
