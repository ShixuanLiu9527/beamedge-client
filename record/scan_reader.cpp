#include "record/scan_reader.h"

#include <algorithm>
#include <cmath>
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
}

beamedge::client::ScanReader::~ScanReader()
{
    this->close();
}

bool beamedge::client::ScanReader::open(const QString &path, QString *error)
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
        return fail(QStringLiteral("Incomplete scan file header"));
    if (prefix.left(8) != QByteArrayLiteral("BEAMSC01"))
        return fail(QStringLiteral("Not a BeamEdge scan recording file"));
    if (GetU16(prefix, 8) != 1)
        return fail(QStringLiteral("Unsupported scan file version"));

    const quint32 json_bytes = GetU32(prefix, 12);
    if (json_bytes == 0 || json_bytes > 4u * 1024u * 1024u)
        return fail(QStringLiteral("Invalid scan metadata length"));
    const QByteArray json = this->file_.read(json_bytes);
    if (json.size() != static_cast<int>(json_bytes))
        return fail(QStringLiteral("Incomplete scan metadata"));

    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
        return fail(QStringLiteral("Invalid scan metadata JSON: %1").arg(parse_error.errorString()));

    this->metadata_ = document.object();
    this->path_ = path;
    this->fileSize_ = this->file_.size();
    this->statistics_ = ScanFileStatistics();
    this->open_ = true;
    this->ended_ = false;
    if (error != nullptr)
        error->clear();
    return true;
}

void beamedge::client::ScanReader::close()
{
    this->file_.close();
    this->metadata_ = QJsonObject();
    this->path_.clear();
    this->fileSize_ = 0;
    this->open_ = false;
    this->ended_ = false;
    this->statistics_ = ScanFileStatistics();
}

qint64 beamedge::client::ScanReader::position() const
{
    return this->open_ ? this->file_.pos() : 0;
}

beamedge::client::ScanReader::Result beamedge::client::ScanReader::next(ScanFrame *frame, QString *error)
{
    if (error != nullptr)
        error->clear();
    if (frame != nullptr)
        *frame = ScanFrame();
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
    if (type == VSCAN_RECORD_END)
    {
        const QByteArray rest = this->file_.read(VSCAN_FOOTER_SIZE - 1);
        this->ended_ = true;
        if (rest.size() != VSCAN_FOOTER_SIZE - 1)
        {
            this->statistics_.truncated = true;
            return Result::End;
        }
        this->statistics_.hasFooter = true;
        return Result::End;
    }
    if (type != VSCAN_RECORD_SCAN)
        return fail(QStringLiteral("Unknown scan record type %1").arg(type));

    const QByteArray rest = this->file_.read(VSCAN_RECORD_HEADER_SIZE - 1);
    if (rest.size() != VSCAN_RECORD_HEADER_SIZE - 1)
        return truncate();
    const QByteArray header = type_bytes + rest;

    const quint32 points_half = GetU32(header, 4);
    const quint32 data_points = GetU32(header, 8);
    const quint32 sample_rate = GetU32(header, 12);
    const qint32 alt_min_mdeg = static_cast<qint32>(GetU32(header, 16));
    const qint32 min_power_mdb = static_cast<qint32>(GetU32(header, 20));
    const qint32 max_power_mdb = static_cast<qint32>(GetU32(header, 24));
    const quint32 data_format = GetU32(header, 28);
    if (data_points > 16u * 1024u * 1024u ||
        data_format != VSCAN_DATA_FORMAT_MILLIDB)
    {
        return fail(QStringLiteral("Invalid scan record format"));
    }

    const quint64 payload_bytes = static_cast<quint64>(data_points) * sizeof(qint32);
    const QByteArray payload = this->file_.read(static_cast<qint64>(payload_bytes));
    if (static_cast<quint64>(payload.size()) != payload_bytes)
        return truncate();

    if (frame != nullptr)
    {
        frame->pointsHalf = points_half;
        frame->dataPoints = data_points;
        frame->sampleRateMilliHz = sample_rate;
        frame->altMinDeg = static_cast<double>(alt_min_mdeg) / 1000.0;
        frame->minPowerDb = static_cast<double>(min_power_mdb) / 1000.0;
        frame->maxPowerDb = static_cast<double>(max_power_mdb) / 1000.0;
        frame->sequence = static_cast<quint32>(GetU64(header, 32));
        frame->timestampNs = GetU64(header, 40);
        frame->arrivalMs = static_cast<qint64>(GetU64(header, 48));
        frame->values.resize(static_cast<int>(data_points));

        const double min_db = frame->minPowerDb;
        const double max_db = frame->maxPowerDb;
        const double span = max_db - min_db;
        for (quint32 i = 0; i < data_points; ++i)
        {
            const qint32 mdb = static_cast<qint32>(GetU32(payload, static_cast<int>(i) * 4));
            const double db = static_cast<double>(mdb) / 1000.0;
            double normalized = span > 1e-9 ? (db - min_db) / span : 0.0;
            normalized = std::max(0.0, std::min(1.0, normalized));
            frame->values[static_cast<int>(i)] = static_cast<quint16>(std::llround(normalized * 65535.0));
        }
    }

    ++this->statistics_.frameCount;
    this->statistics_.pointCount += data_points;
    this->statistics_.payloadBytes += payload_bytes;
    return Result::Frame;
}
