#include "net/update_client.h"

#include <algorithm>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTcpSocket>
#include <QTimer>

namespace
{
    bool ParseJsonObject(const QByteArray &payload, QJsonObject *object, QString *error)
    {
        QJsonParseError parse_error;
        const QJsonDocument document = QJsonDocument::fromJson(payload, &parse_error);
        if (parse_error.error != QJsonParseError::NoError || !document.isObject())
        {
            if (error != nullptr)
                *error = QStringLiteral("Invalid update response JSON: %1").arg(parse_error.errorString());
            return false;
        }
        if (object != nullptr)
            *object = document.object();
        return true;
    }

    qint64 ReadInteger(const QJsonValue &value, qint64 fallback)
    {
        if (value.isDouble())
            return static_cast<qint64>(value.toDouble(fallback));
        if (value.isString())
        {
            bool ok = false;
            const qint64 parsed = value.toString().toLongLong(&ok);
            return ok ? parsed : fallback;
        }
        return fallback;
    }

    QString ReadString(const QJsonValue &value, const QString &fallback = QString())
    {
        return value.isString() ? value.toString() : fallback;
    }
}

beamedge::client::UpdateClient::UpdateClient(QObject *parent)
    : QObject(parent)
{
    this->socket_ = new QTcpSocket(this);
    QObject::connect(this->socket_, &QTcpSocket::connected, this, &UpdateClient::onConnected);
    QObject::connect(this->socket_, &QTcpSocket::disconnected, this, &UpdateClient::onDisconnected);
    QObject::connect(this->socket_, &QTcpSocket::readyRead, this, &UpdateClient::onReadyRead);
    QObject::connect(this->socket_, &QAbstractSocket::errorOccurred, this, &UpdateClient::onSocketError);

    this->timer_ = new QTimer(this);
    this->timer_->setSingleShot(true);
    QObject::connect(this->timer_, &QTimer::timeout, this, &UpdateClient::onTimeout);

    this->parser_ = std::make_unique<FrameParser>(
        [this](const FrameHeader &header, const QByteArray &payload)
        { this->onFrame(header, payload); },
        [this](const QString &error)
        { this->onParserError(error); });
}

beamedge::client::UpdateClient::~UpdateClient()
{
    if (this->timer_ != nullptr)
        this->timer_->stop();
    if (this->socket_ != nullptr)
    {
        this->socket_->disconnect(this);
        this->socket_->abort();
    }
    if (this->file_.isOpen())
        this->file_.close();
}

bool beamedge::client::UpdateClient::isActive() const
{
    return this->state_ != State::Idle && this->state_ != State::Done;
}

void beamedge::client::UpdateClient::start(const QString &host,
                                           quint16 port,
                                           const QString &token,
                                           const QString &packagePath,
                                           const QString &sha256,
                                           int chunkBytes,
                                           int timeoutMs)
{
    if (this->isActive())
        this->cancel();
    this->timer_->stop();
    this->socket_->abort();
    if (this->file_.isOpen())
        this->file_.close();
    this->parser_->reset();
    this->state_ = State::Idle;

    this->host_ = host.trimmed();
    this->port_ = port;
    this->token_ = token;
    this->packagePath_ = packagePath;
    this->expectedSha256_ = sha256.trimmed().toLower();
    this->chunkBytes_ = std::max(1, std::min(chunkBytes, static_cast<int>(MAX_PAYLOAD_BYTES)));
    this->timeoutMs_ = timeoutMs > 0 ? timeoutMs : 30000;
    this->sentBytes_ = 0;
    this->totalBytes_ = 0;
    this->nextRequestId_ = 1;
    this->pendingRequestId_ = 0;

    if (this->host_.isEmpty())
    {
        emit this->finished(false, QStringLiteral("failed"), QStringLiteral("Server address is empty"),
                            QStringLiteral("invalid_host"));
        return;
    }
    if (this->token_.isEmpty())
    {
        emit this->finished(false, QStringLiteral("failed"), QStringLiteral("Update token is empty"),
                            QStringLiteral("invalid_token"));
        return;
    }
    if (port == 0)
    {
        emit this->finished(false, QStringLiteral("failed"), QStringLiteral("Invalid updater port"),
                            QStringLiteral("invalid_port"));
        return;
    }
    if (this->expectedSha256_.size() != 64)
    {
        emit this->finished(false, QStringLiteral("failed"), QStringLiteral("Invalid SHA-256 format"),
                            QStringLiteral("invalid_sha256"));
        return;
    }

    this->file_.setFileName(this->packagePath_);
    if (!this->file_.open(QIODevice::ReadOnly))
    {
        emit this->finished(false, QStringLiteral("failed"),
                            QStringLiteral("Failed to open update package: ") + this->file_.errorString(),
                            QStringLiteral("open_failed"));
        return;
    }
    this->totalBytes_ = this->file_.size();
    if (this->totalBytes_ <= 0 || this->totalBytes_ > 64LL * 1024 * 1024)
    {
        this->file_.close();
        emit this->finished(false, QStringLiteral("failed"),
                            QStringLiteral("Update package size must be between 1 byte and 64 MiB"),
                            QStringLiteral("invalid_size"));
        return;
    }

    this->state_ = State::Connecting;
    this->socket_->connectToHost(this->host_, this->port_);
    this->restartTimer();
    emit this->logMessage(QStringLiteral("Connecting to updater port %1:%2").arg(this->host_).arg(this->port_));
}

void beamedge::client::UpdateClient::cancel()
{
    if (this->state_ == State::Idle || this->state_ == State::Done)
        return;
    this->state_ = State::Done;
    this->timer_->stop();
    this->socket_->abort();
    if (this->file_.isOpen())
        this->file_.close();
    emit this->logMessage(QStringLiteral("Server update upload cancelled"));
    emit this->finished(false, QStringLiteral("cancelled"), QStringLiteral("Cancelled"),
                        QStringLiteral("cancelled"));
}

void beamedge::client::UpdateClient::restartTimer()
{
    if (this->timer_ != nullptr)
        this->timer_->start(this->timeoutMs_);
}

void beamedge::client::UpdateClient::onConnected()
{
    if (this->state_ != State::Connecting)
        return;
    this->sendHello();
}

void beamedge::client::UpdateClient::onDisconnected()
{
    if (this->state_ == State::Done || this->state_ == State::Idle)
        return;
    this->fail(QStringLiteral("connection_closed"), QStringLiteral("Update connection closed"));
}

void beamedge::client::UpdateClient::onReadyRead()
{
    if (this->socket_ == nullptr)
        return;
    const QByteArray data = this->socket_->readAll();
    if (!data.isEmpty())
        this->parser_->append(data);
}

void beamedge::client::UpdateClient::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    if (this->state_ == State::Done || this->state_ == State::Idle)
        return;
    this->fail(QStringLiteral("network_error"),
               QStringLiteral("Update connection error: ") + this->socket_->errorString());
}

void beamedge::client::UpdateClient::onTimeout()
{
    if (this->state_ == State::Done || this->state_ == State::Idle)
        return;
    this->fail(QStringLiteral("timeout"), QStringLiteral("Timed out waiting for server update response"));
}

void beamedge::client::UpdateClient::onParserError(const QString &error)
{
    this->fail(QStringLiteral("protocol_error"), error);
}

void beamedge::client::UpdateClient::sendHello()
{
    QJsonObject hello;
    hello["token"] = this->token_;
    hello["size"] = QString::number(this->totalBytes_);
    hello["sha256"] = this->expectedSha256_;
    const QByteArray frame = encodeJsonFrame(MessageType::UpdateHello, 0, hello, 0);
    const qint64 written = this->socket_->write(frame);
    if (written != frame.size())
    {
        this->fail(QStringLiteral("send_failed"), QStringLiteral("Failed to send update request"));
        return;
    }
    this->state_ = State::WaitReady;
    this->restartTimer();
}

void beamedge::client::UpdateClient::sendNextChunk()
{
    if (this->sentBytes_ >= this->totalBytes_)
    {
        this->sendFinish();
        return;
    }
    if (!this->file_.seek(this->sentBytes_))
    {
        this->fail(QStringLiteral("seek_failed"), QStringLiteral("Failed to seek in update package"));
        return;
    }
    const qint64 remaining = this->totalBytes_ - this->sentBytes_;
    const qint64 to_read = std::min<qint64>(this->chunkBytes_, remaining);
    const QByteArray chunk = this->file_.read(to_read);
    if (chunk.size() != to_read)
    {
        this->fail(QStringLiteral("read_failed"), QStringLiteral("Failed to read update package"));
        return;
    }
    quint32 request_id = this->nextRequestId_++;
    if (request_id == 0)
        request_id = this->nextRequestId_++;
    const QByteArray frame = encodeFrame(MessageType::UpdateChunk,
                                         request_id,
                                         static_cast<quint64>(this->sentBytes_),
                                         chunk);
    const qint64 written = this->socket_->write(frame);
    if (written != frame.size())
    {
        this->fail(QStringLiteral("send_failed"), QStringLiteral("Failed to send update data chunk"));
        return;
    }
    this->pendingRequestId_ = request_id;
    this->state_ = State::WaitAck;
    this->restartTimer();
}

void beamedge::client::UpdateClient::sendFinish()
{
    const QByteArray frame = encodeJsonFrame(MessageType::UpdateFinish, 0, QJsonObject(), 0);
    const qint64 written = this->socket_->write(frame);
    if (written != frame.size())
    {
        this->fail(QStringLiteral("send_failed"), QStringLiteral("Failed to send update complete request"));
        return;
    }
    this->state_ = State::WaitResult;
    this->restartTimer();
    emit this->logMessage(QStringLiteral("Update package upload complete; waiting for server verification"));
}

void beamedge::client::UpdateClient::onFrame(const FrameHeader &header, const QByteArray &payload)
{
    if (this->state_ == State::Done)
        return;

    QJsonObject object;
    QString parse_error;
    if (header.type == MessageType::UpdateReady)
    {
        if (this->state_ != State::WaitReady)
        {
            this->fail(QStringLiteral("unexpected_frame"), QStringLiteral("Unexpected UPDATE_READY received"));
            return;
        }
        if (!ParseJsonObject(payload, &object, &parse_error))
        {
            this->fail(QStringLiteral("invalid_json"), parse_error);
            return;
        }
        if (!object.value(QStringLiteral("ok")).toBool(false))
        {
            const QString error = ReadString(object.value(QStringLiteral("error")),
                                             QStringLiteral("begin_upload_failed"));
            const QString info = ReadString(object.value(QStringLiteral("info")));
            this->fail(error, info.isEmpty() ? QStringLiteral("Server rejected update upload") : info);
            return;
        }
        const qint64 resume_offset = ReadInteger(object.value(QStringLiteral("resume_offset")), 0);
        const qint64 chunk_size = ReadInteger(object.value(QStringLiteral("chunk_size")),
                                              this->chunkBytes_);
        if (resume_offset < 0 || resume_offset > this->totalBytes_)
        {
            this->fail(QStringLiteral("invalid_resume"), QStringLiteral("Server returned invalid resume offset"));
            return;
        }
        if (chunk_size > 0)
            this->chunkBytes_ = static_cast<int>(std::min<qint64>(chunk_size, MAX_PAYLOAD_BYTES));
        if (chunk_size <= 0)
            this->chunkBytes_ = std::min(1024 * 1024, static_cast<int>(MAX_PAYLOAD_BYTES));
        this->sentBytes_ = resume_offset;
        emit this->progress(this->sentBytes_, this->totalBytes_);
        if (resume_offset > 0)
            emit this->logMessage(QStringLiteral("Resuming upload from byte %1").arg(resume_offset));
        this->sendNextChunk();
        return;
    }

    if (header.type == MessageType::UpdateAck)
    {
        if (this->state_ != State::WaitAck)
        {
            this->fail(QStringLiteral("unexpected_frame"), QStringLiteral("Unexpected UPDATE_ACK received"));
            return;
        }
        if (header.requestId != this->pendingRequestId_)
        {
            this->fail(QStringLiteral("unexpected_ack"), QStringLiteral("Update chunk acknowledgement ID mismatch"));
            return;
        }
        if (!ParseJsonObject(payload, &object, &parse_error))
        {
            this->fail(QStringLiteral("invalid_json"), parse_error);
            return;
        }
        if (!object.value(QStringLiteral("ok")).toBool(false))
        {
            const QString error = ReadString(object.value(QStringLiteral("error")),
                                             QStringLiteral("chunk_failed"));
            const QString info = ReadString(object.value(QStringLiteral("info")));
            this->fail(error, info.isEmpty() ? QStringLiteral("Update data chunk upload failed") : info);
            return;
        }
        const qint64 received = ReadInteger(object.value(QStringLiteral("received")), -1);
        if (received < this->sentBytes_ || received > this->totalBytes_)
        {
            this->fail(QStringLiteral("invalid_ack"), QStringLiteral("Server returned invalid received byte count"));
            return;
        }
        this->sentBytes_ = received;
        emit this->progress(this->sentBytes_, this->totalBytes_);
        if (this->sentBytes_ >= this->totalBytes_)
            this->sendFinish();
        else
            this->sendNextChunk();
        return;
    }

    if (header.type == MessageType::UpdateResult)
    {
        if (this->state_ != State::WaitResult)
        {
            this->fail(QStringLiteral("unexpected_frame"), QStringLiteral("Unexpected UPDATE_RESULT received"));
            return;
        }
        if (!ParseJsonObject(payload, &object, &parse_error))
        {
            this->fail(QStringLiteral("invalid_json"), parse_error);
            return;
        }
        const QString state = ReadString(object.value(QStringLiteral("state")), QStringLiteral("failed"));
        const QString info = ReadString(object.value(QStringLiteral("info")));
        if (object.value(QStringLiteral("ok")).toBool(false))
        {
            this->succeed(state, info);
            return;
        }
        const QString error = ReadString(object.value(QStringLiteral("error")),
                                         QStringLiteral("verify_failed"));
        this->fail(error, info.isEmpty() ? QStringLiteral("Server failed to verify update package") : info);
        return;
    }

    this->fail(QStringLiteral("unexpected_frame"),
               QStringLiteral("Received unexpected message type: ") + messageTypeName(header.type));
}

void beamedge::client::UpdateClient::fail(const QString &error, const QString &info)
{
    if (this->state_ == State::Done || this->state_ == State::Idle)
        return;
    this->state_ = State::Done;
    this->timer_->stop();
    this->socket_->abort();
    if (this->file_.isOpen())
        this->file_.close();
    const QString message = info.isEmpty() ? error : info;
    emit this->logMessage(QStringLiteral("Update failed: ") + message);
    emit this->finished(false, QStringLiteral("failed"), info.isEmpty() ? error : info, error);
}

void beamedge::client::UpdateClient::succeed(const QString &state, const QString &info)
{
    if (this->state_ == State::Done || this->state_ == State::Idle)
        return;
    this->state_ = State::Done;
    this->timer_->stop();
    this->socket_->abort();
    if (this->file_.isOpen())
        this->file_.close();
    emit this->logMessage(QStringLiteral("Update package verified, server state: ") + state);
    emit this->finished(true, state, info, QString());
}
