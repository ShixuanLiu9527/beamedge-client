#include "core/frame_protocol.h"

#include <cstring>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonParseError>

namespace
{
    const QByteArray FRAME_MAGIC("BEAM", 4);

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

    quint16 GetU16(const QByteArray &bytes, int offset)
    {
        return static_cast<quint16>(static_cast<quint8>(bytes[offset])) |
               static_cast<quint16>(static_cast<quint16>(static_cast<quint8>(bytes[offset + 1])) << 8);
    }

    quint32 GetU32(const QByteArray &bytes, int offset)
    {
        return static_cast<quint32>(static_cast<quint8>(bytes[offset])) |
               (static_cast<quint32>(static_cast<quint8>(bytes[offset + 1])) << 8) |
               (static_cast<quint32>(static_cast<quint8>(bytes[offset + 2])) << 16) |
               (static_cast<quint32>(static_cast<quint8>(bytes[offset + 3])) << 24);
    }

    quint64 GetU64(const QByteArray &bytes, int offset)
    {
        quint64 value = 0;
        for (int i = 7; i >= 0; i--)
            value = (value << 8) | static_cast<quint8>(bytes[offset + i]);
        return value;
    }

    bool IsKnownType(beamedge::client::MessageType type)
    {
        switch (type)
        {
        case beamedge::client::MessageType::ControlRequest:
        case beamedge::client::MessageType::ControlResponse:
        case beamedge::client::MessageType::BfData:
        case beamedge::client::MessageType::ScanData:
        case beamedge::client::MessageType::InferenceData:
        case beamedge::client::MessageType::ModelData:
        case beamedge::client::MessageType::UpdateHello:
        case beamedge::client::MessageType::UpdateReady:
        case beamedge::client::MessageType::UpdateChunk:
        case beamedge::client::MessageType::UpdateAck:
        case beamedge::client::MessageType::UpdateFinish:
        case beamedge::client::MessageType::UpdateResult:
            return true;
        default:
            return false;
        }
    }

    void SetError(QString *error, const QString &message)
    {
        if (error != nullptr)
            *error = message;
    }
}

QString beamedge::client::messageTypeName(MessageType type)
{
    switch (type)
    {
    case MessageType::ControlRequest:
        return "control_request";
    case MessageType::ControlResponse:
        return "control_response";
    case MessageType::BfData:
        return "bf_data";
    case MessageType::ScanData:
        return "scan_data";
    case MessageType::InferenceData:
        return "inference_data";
    case MessageType::ModelData:
        return "model_data";
    case MessageType::UpdateHello:
        return "update_hello";
    case MessageType::UpdateReady:
        return "update_ready";
    case MessageType::UpdateChunk:
        return "update_chunk";
    case MessageType::UpdateAck:
        return "update_ack";
    case MessageType::UpdateFinish:
        return "update_finish";
    case MessageType::UpdateResult:
        return "update_result";
    default:
        return "unknown";
    }
}

QByteArray beamedge::client::encodeFrame(MessageType type,
                                         quint32 requestId,
                                         quint64 sequence,
                                         const QByteArray &payload)
{
    QByteArray frame(FRAME_HEADER_SIZE + payload.size(), Qt::Uninitialized);
    std::memcpy(frame.data(), FRAME_MAGIC.constData(), 4);
    PutU16(frame, 4, PROTOCOL_VERSION);
    PutU16(frame, 6, static_cast<quint16>(type));
    PutU32(frame, 8, 0);
    PutU32(frame, 12, static_cast<quint32>(payload.size()));
    PutU32(frame, 16, requestId);
    PutU32(frame, 20, 0);
    PutU64(frame, 24, sequence);
    PutU64(frame, 32, 0);
    if (!payload.isEmpty())
        std::memcpy(frame.data() + FRAME_HEADER_SIZE, payload.constData(), static_cast<size_t>(payload.size()));
    return frame;
}

QByteArray beamedge::client::encodeJsonFrame(MessageType type,
                                             quint32 requestId,
                                             const QJsonObject &payload,
                                             quint64 sequence)
{
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    return encodeFrame(type, requestId, sequence, bytes);
}

QByteArray beamedge::client::encodeControlRequest(quint32 requestId, const QString &cmd, const QJsonObject &params)
{
    QJsonObject root;
    root["cmd"] = cmd;
    root["params"] = params;
    return encodeJsonFrame(MessageType::ControlRequest, requestId, root, 0);
}

bool beamedge::client::decodeFrameHeader(const QByteArray &bytes, FrameHeader *header, QString *error)
{
    if (header == nullptr || bytes.size() < FRAME_HEADER_SIZE)
    {
        SetError(error, QStringLiteral("Frame header too short"));
        return false;
    }
    if (std::memcmp(bytes.constData(), FRAME_MAGIC.constData(), 4) != 0)
    {
        SetError(error, QStringLiteral("Invalid frame magic"));
        return false;
    }
    header->version = GetU16(bytes, 4);
    header->type = static_cast<MessageType>(GetU16(bytes, 6));
    header->flags = GetU32(bytes, 8);
    header->payloadBytes = GetU32(bytes, 12);
    header->requestId = GetU32(bytes, 16);
    header->sequence = GetU64(bytes, 24);
    header->timestampNs = GetU64(bytes, 32);
    if (header->version != PROTOCOL_VERSION)
    {
        SetError(error, QStringLiteral("Protocol version mismatch"));
        return false;
    }
    if (!IsKnownType(header->type))
    {
        SetError(error, QStringLiteral("Unknown message type"));
        return false;
    }
    if (header->payloadBytes > MAX_PAYLOAD_BYTES)
    {
        SetError(error, QStringLiteral("Payload exceeds maximum length"));
        return false;
    }
    return true;
}

bool beamedge::client::parseBfFrame(const FrameHeader &header,
                                 const QByteArray &payload,
                                 BeamFrame *frame,
                                 QString *error)
{
    if (frame == nullptr || header.type != MessageType::BfData)
    {
        SetError(error, QStringLiteral("Not a BF frame"));
        return false;
    }
    if (payload.size() < DATA_HEADER_SIZE)
    {
        SetError(error, QStringLiteral("BF data header too short"));
        return false;
    }
    BfDataHeader data;
    data.sampleRateMilliHz = GetU32(payload, 0);
    data.sampleCount = GetU32(payload, 4);
    data.sampleFormat = GetU32(payload, 8);
    if (data.sampleFormat != 1)
    {
        SetError(error, QStringLiteral("Unsupported BF quantization format"));
        return false;
    }
    const quint64 expected = static_cast<quint64>(DATA_HEADER_SIZE) + static_cast<quint64>(data.sampleCount) * 4ULL;
    if (expected != static_cast<quint64>(payload.size()))
    {
        SetError(error, QStringLiteral("BF sample count does not match payload"));
        return false;
    }
    frame->sequence = header.sequence;
    frame->timestampNs = header.timestampNs;
    frame->sampleRateMilliHz = data.sampleRateMilliHz;
    /* Inference results moved to INFERENCE_DATA. */
    frame->inferenceIdentity = -1;
    frame->inferenceValid = false;
    frame->samples.resize(static_cast<int>(data.sampleCount));
    for (quint32 i = 0; i < data.sampleCount; i++)
        frame->samples[static_cast<int>(i)] = static_cast<qint32>(GetU32(payload, DATA_HEADER_SIZE + static_cast<int>(i) * 4));
    frame->arrivalMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

bool beamedge::client::parseInferenceFrame(const FrameHeader &header,
                                        const QByteArray &payload,
                                        InferenceFrame *frame,
                                        QString *error)
{
    if (frame == nullptr || header.type != MessageType::InferenceData)
    {
        SetError(error, QStringLiteral("Not an inference frame"));
        return false;
    }
    if (payload.size() < DATA_HEADER_SIZE)
    {
        SetError(error, QStringLiteral("Inference data header too short"));
        return false;
    }
    InferenceDataHeader data;
    data.tensorLength = GetU32(payload, 0);
    data.dataFormat = GetU32(payload, 4);
    if (data.dataFormat != 1)
    {
        SetError(error, QStringLiteral("Unsupported inference quantization format"));
        return false;
    }
    const quint64 expected = static_cast<quint64>(DATA_HEADER_SIZE) +
                             static_cast<quint64>(data.tensorLength) * 4ULL;
    if (expected != static_cast<quint64>(payload.size()))
    {
        SetError(error, QStringLiteral("Inference tensor length does not match payload"));
        return false;
    }
    frame->sequence = header.sequence;
    frame->timestampNs = header.timestampNs;
    frame->values.resize(static_cast<int>(data.tensorLength));
    for (quint32 i = 0; i < data.tensorLength; i++)
    {
        frame->values[static_cast<int>(i)] =
            static_cast<qint32>(GetU32(payload, DATA_HEADER_SIZE + static_cast<int>(i) * 4));
    }
    frame->arrivalMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

bool beamedge::client::parseScanFrame(const FrameHeader &header,
                                   const QByteArray &payload,
                                   ScanFrame *frame,
                                   QString *error)
{
    if (frame == nullptr || header.type != MessageType::ScanData)
    {
        SetError(error, QStringLiteral("Not a scan frame"));
        return false;
    }
    if (payload.size() < DATA_HEADER_SIZE)
    {
        SetError(error, QStringLiteral("Scan data header too short"));
        return false;
    }
    ScanDataHeader data;
    data.pointsHalf = GetU32(payload, 0);
    data.dataPoints = GetU32(payload, 4);
    data.sampleRateMilliHz = GetU32(payload, 8);
    data.altMinMdeg = static_cast<qint32>(GetU32(payload, 12));
    data.minPowerMdb = static_cast<qint32>(GetU32(payload, 16));
    data.maxPowerMdb = static_cast<qint32>(GetU32(payload, 20));
    data.scanFormat = GetU32(payload, 24);
    if (data.scanFormat != 1)
    {
        SetError(error, QStringLiteral("Unsupported scan format"));
        return false;
    }
    const quint64 expected = static_cast<quint64>(DATA_HEADER_SIZE) + static_cast<quint64>(data.dataPoints) * 2ULL;
    if (expected != static_cast<quint64>(payload.size()))
    {
        SetError(error, QStringLiteral("Scan point count does not match payload"));
        return false;
    }
    frame->sequence = header.sequence;
    frame->timestampNs = header.timestampNs;
    frame->pointsHalf = data.pointsHalf;
    frame->dataPoints = data.dataPoints;
    frame->sampleRateMilliHz = data.sampleRateMilliHz;
    frame->altMinDeg = static_cast<double>(data.altMinMdeg) / 1000.0;
    frame->minPowerDb = static_cast<double>(data.minPowerMdb) / 1000.0;
    frame->maxPowerDb = static_cast<double>(data.maxPowerMdb) / 1000.0;
    frame->values.resize(static_cast<int>(data.dataPoints));
    for (quint32 i = 0; i < data.dataPoints; i++)
        frame->values[static_cast<int>(i)] = GetU16(payload, DATA_HEADER_SIZE + static_cast<int>(i) * 2);
    frame->arrivalMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

bool beamedge::client::parseControlResponse(const FrameHeader &header,
                                         const QByteArray &payload,
                                         ControlResponse *response,
                                         QString *error)
{
    if (response == nullptr || header.type != MessageType::ControlResponse)
    {
        SetError(error, QStringLiteral("Not a control response frame"));
        return false;
    }
    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
    {
        SetError(error, QStringLiteral("Failed to parse control response JSON"));
        return false;
    }
    const QJsonObject object = document.object();
    response->requestId = header.requestId;
    response->cmd = object.value("cmd").toString();
    response->ok = object.value("ok").toBool(false);
    response->error = object.value("error").toInt(6);
    response->info = object.value("info").toString();
    response->params = object.value("params").toObject();
    if (!object.contains("ok"))
    {
        SetError(error, QStringLiteral("Control response missing ok field"));
        return false;
    }
    return true;
}

beamedge::client::FrameParser::FrameParser(FrameHandler frameHandler, ErrorHandler errorHandler)
    : frameHandler_(std::move(frameHandler)), errorHandler_(std::move(errorHandler))
{
}

void beamedge::client::FrameParser::append(const QByteArray &data)
{
    if (data.isEmpty())
        return;
    this->buffer_.append(data);
    while (true)
    {
        if (this->buffer_.size() < FRAME_HEADER_SIZE)
            return;
        FrameHeader header;
        QString error;
        if (!decodeFrameHeader(this->buffer_.left(FRAME_HEADER_SIZE), &header, &error))
        {
            this->fail(error);
            return;
        }
        const int total = FRAME_HEADER_SIZE + static_cast<int>(header.payloadBytes);
        if (this->buffer_.size() < total)
            return;
        const QByteArray payload = this->buffer_.mid(FRAME_HEADER_SIZE, static_cast<int>(header.payloadBytes));
        this->buffer_.remove(0, total);
        if (this->frameHandler_)
            this->frameHandler_(header, payload);
    }
}

void beamedge::client::FrameParser::reset()
{
    this->buffer_.clear();
}

void beamedge::client::FrameParser::fail(const QString &error)
{
    this->buffer_.clear();
    if (this->errorHandler_)
        this->errorHandler_(error);
}
