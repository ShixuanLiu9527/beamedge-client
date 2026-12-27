#include "net/control_client.h"

#include <algorithm>
#include <QDateTime>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QThread>
#include <QTimer>

beamedge::client::ControlClient::ControlClient(std::shared_ptr<FrameQueue<BeamFrame>> beamQueue,
                                             std::shared_ptr<FrameQueue<ScanFrame>> scanQueue,
                                             std::shared_ptr<FrameQueue<InferenceFrame>> inferenceQueue,
                                             int commandTimeoutMs,
                                             int heartbeatIntervalMs,
                                             int heartbeatTimeoutMs,
                                             QObject *parent)
    : QObject(parent),
      beamQueue_(std::move(beamQueue)),
      scanQueue_(std::move(scanQueue)),
      inferenceQueue_(std::move(inferenceQueue)),
      commandTimeoutMs_(commandTimeoutMs),
      heartbeatIntervalMs_(heartbeatIntervalMs),
      heartbeatTimeoutMs_(heartbeatTimeoutMs)
{
    this->parser_ = std::make_unique<FrameParser>(
        [this](const FrameHeader &header, const QByteArray &payload)
        { this->onFrame(header, payload); },
        [this](const QString &error)
        { this->onParserError(error); });
}

beamedge::client::ControlClient::~ControlClient()
{
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->stop();
    if (this->heartbeatTimer_ != nullptr)
        this->heartbeatTimer_->stop();
    if (this->socket_ != nullptr)
    {
        this->socket_->disconnect(this);
        this->socket_->abort();
    }
}

void beamedge::client::ControlClient::initialize()
{
    if (this->initialized_)
        return;
    this->initialized_ = true;

    this->socket_ = new QTcpSocket(this);
    QObject::connect(this->socket_, &QTcpSocket::connected, this, &ControlClient::onConnected);
    QObject::connect(this->socket_, &QTcpSocket::disconnected, this, &ControlClient::onDisconnected);
    QObject::connect(this->socket_, &QTcpSocket::readyRead, this, &ControlClient::onReadyRead);
    QObject::connect(this->socket_, &QAbstractSocket::errorOccurred, this, &ControlClient::onSocketError);
    QObject::connect(this->socket_, &QTcpSocket::bytesWritten, this, [this](qint64 bytes)
                     {
                         if (bytes <= 0)
                             return;
                         qint64 current = this->pendingWriteBytes_.load();
                         while (current > 0)
                         {
                             const qint64 next = current > bytes ? current - bytes : 0;
                             if (this->pendingWriteBytes_.compare_exchange_weak(current, next))
                                 break;
                         }
                     });

    this->connectTimer_ = new QTimer(this);
    this->connectTimer_->setSingleShot(true);
    QObject::connect(this->connectTimer_, &QTimer::timeout, this, [this]()
                     {
                         if (this->socket_ != nullptr &&
                             this->socket_->state() != QAbstractSocket::ConnectedState)
                             this->abortWithError(QStringLiteral("Connection timeout"));
                     });

    this->commandTimer_ = new QTimer(this);
    this->commandTimer_->setSingleShot(true);
    QObject::connect(this->commandTimer_, &QTimer::timeout, this, [this]()
                     {
                         if (this->busy_)
                             this->finishCurrent(false, -2, QStringLiteral("Command timeout"), QJsonObject());
                     });

    this->heartbeatTimer_ = new QTimer(this);
    this->heartbeatTimer_->setInterval(std::max(250, this->heartbeatIntervalMs_));
    QObject::connect(this->heartbeatTimer_, &QTimer::timeout, this, &ControlClient::onHeartbeatTimer);
}

void beamedge::client::ControlClient::connectToServer(const QString &host, quint16 port, int timeoutMs)
{
    if (QThread::currentThread() != this->thread())
    {
        QMetaObject::invokeMethod(this, [this, host, port, timeoutMs]()
                                  { this->doConnect(host, port, timeoutMs); }, Qt::QueuedConnection);
        return;
    }
    this->doConnect(host, port, timeoutMs);
}

void beamedge::client::ControlClient::disconnectFromServer()
{
    if (QThread::currentThread() != this->thread())
    {
        QMetaObject::invokeMethod(this, [this]()
                                  { this->doDisconnect(); }, Qt::QueuedConnection);
        return;
    }
    this->doDisconnect();
}

void beamedge::client::ControlClient::sendCommand(const QString &cmd, const QJsonObject &params)
{
    if (QThread::currentThread() != this->thread())
    {
        QMetaObject::invokeMethod(this, [this, cmd, params]()
                                  { this->doSendCommand(cmd, params); }, Qt::QueuedConnection);
        return;
    }
    this->doSendCommand(cmd, params);
}

void beamedge::client::ControlClient::setRecorder(const std::shared_ptr<RecordingWriter> &recorder)
{
    std::lock_guard<std::mutex> lock(this->recorderMutex_);
    this->recorder_ = recorder;
}

void beamedge::client::ControlClient::setScanRecorder(const std::shared_ptr<ScanRecordingWriter> &recorder)
{
    std::lock_guard<std::mutex> lock(this->recorderMutex_);
    this->scanRecorder_ = recorder;
}

void beamedge::client::ControlClient::doShutdown()
{
    this->doDisconnect();
    this->stopHeartbeat();
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->stop();
    this->commandQueue_.clear();
    this->busy_ = false;
    this->currentCommand_ = Command();
    if (this->parser_)
        this->parser_->reset();
}

void beamedge::client::ControlClient::doConnect(const QString &host, quint16 port, int timeoutMs)
{
    this->initialize();
    this->stopHeartbeat();
    this->pendingWriteBytes_.store(0);
    this->lastBfFrameMs_.store(0);
    this->beamQueue_->clear();
    this->scanQueue_->clear();
    this->inferenceQueue_->clear();
    this->parser_->reset();
    this->commandQueue_.clear();
    this->busy_ = false;
    this->currentCommand_ = Command();
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->stop();

    if (this->socket_->state() != QAbstractSocket::UnconnectedState)
        this->socket_->abort();
    if (host.trimmed().isEmpty())
    {
        emit this->connectionChanged(false, QStringLiteral("Server address is empty"));
        return;
    }

    this->socket_->connectToHost(host.trimmed(), port);
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->start(timeoutMs <= 0 ? 3000 : timeoutMs);
    emit this->connectionChanged(false, QStringLiteral("Connecting..."));
}

void beamedge::client::ControlClient::doDisconnect()
{
    this->stopHeartbeat();
    if (this->socket_ != nullptr && this->socket_->state() != QAbstractSocket::UnconnectedState)
    {
        this->socket_->abort();
    }
    this->pendingWriteBytes_.store(0);
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->stop();
    this->commandQueue_.clear();
    this->busy_ = false;
    this->currentCommand_ = Command();
    if (this->parser_)
        this->parser_->reset();
    if (!this->connected_.load())
        emit this->connectionChanged(false, QStringLiteral("Not connected"));
}

void beamedge::client::ControlClient::doSendCommand(const QString &cmd, const QJsonObject &params)
{
    this->initialize();
    quint32 request_id = this->nextRequestId_++;
    if (request_id == 0)
        request_id = this->nextRequestId_++;
    if (!this->connected_.load())
    {
        emit this->commandFinished(request_id, cmd, false, -1, QStringLiteral("Not connected to server"), QJsonObject());
        return;
    }
    Command command;
    command.requestId = request_id;
    command.cmd = cmd;
    command.params = params;
    this->commandQueue_.enqueue(command);
    this->sendNext();
}

void beamedge::client::ControlClient::sendModelData(const QByteArray &payload)
{
    if (QThread::currentThread() != this->thread())
    {
        QMetaObject::invokeMethod(this, [this, payload]()
                                  { this->doSendModelData(payload); }, Qt::QueuedConnection);
        return;
    }
    this->doSendModelData(payload);
}

void beamedge::client::ControlClient::doSendModelData(const QByteArray &payload)
{
    if (!this->connected_.load() || this->socket_ == nullptr)
    {
        emit this->protocolError(QStringLiteral("Model data send failed: not connected to server"));
        return;
    }
    if (payload.isEmpty() || static_cast<quint32>(payload.size()) > MAX_PAYLOAD_BYTES)
    {
        emit this->protocolError(QStringLiteral("Invalid model data chunk length"));
        return;
    }
    const QByteArray frame = encodeFrame(MessageType::ModelData, 0, 0, payload);
    const qint64 written = this->socket_->write(frame);
    if (written != frame.size())
    {
        this->abortWithError(QStringLiteral("Model data send failed"));
        return;
    }
    this->pendingWriteBytes_ += frame.size();
    this->sentBytes_ += static_cast<quint64>(frame.size());
}

void beamedge::client::ControlClient::onConnected()
{
    this->connected_ = true;
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (this->socket_ != nullptr)
        this->socket_->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    emit this->connectionChanged(true, QStringLiteral("Connected"));
    this->startHeartbeat();
    this->sendNext();
}

void beamedge::client::ControlClient::onDisconnected()
{
    this->connected_ = false;
    this->stopHeartbeat();
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->stop();
    if (this->busy_)
        this->finishCurrent(false, -3, QStringLiteral("Connection closed"), QJsonObject());
    this->commandQueue_.clear();
    this->currentCommand_ = Command();
    this->busy_ = false;
    if (this->parser_)
        this->parser_->reset();
    emit this->connectionChanged(false, QStringLiteral("Connection closed"));
}

void beamedge::client::ControlClient::onReadyRead()
{
    if (this->socket_ == nullptr)
        return;
    const QByteArray data = this->socket_->readAll();
    if (data.isEmpty())
        return;
    this->receivedBytes_ += static_cast<quint64>(data.size());
    this->parser_->append(data);
}

void beamedge::client::ControlClient::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    if (this->socket_ == nullptr)
        return;
    const QString detail = QStringLiteral("Network error: ") + this->socket_->errorString();
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (!this->connected_.load())
        emit this->connectionChanged(false, detail);
    else
        qWarning() << "[client]" << detail;
}

void beamedge::client::ControlClient::onFrame(const FrameHeader &header, const QByteArray &payload)
{
    QString error;
    if (header.type == MessageType::ControlResponse)
    {
        ControlResponse response;
        if (!parseControlResponse(header, payload, &response, &error))
        {
            this->abortWithError(error);
            return;
        }
        if (this->heartbeatPending_ && response.requestId == this->heartbeatRequestId_)
        {
            this->heartbeatPending_ = false;
            if (!response.ok && !this->heartbeatRejectedLogged_)
            {
                this->heartbeatRejectedLogged_ = true;
                qWarning() << "[client] heartbeat rejected (server may not support ping):"
                           << response.info;
            }
            return;
        }
        if (!this->busy_ || response.requestId != this->currentCommand_.requestId)
        {
            qWarning() << "[client] unexpected control response id" << response.requestId;
            return;
        }
        if (this->commandTimer_ != nullptr)
            this->commandTimer_->stop();
        this->busy_ = false;
        const Command command = this->currentCommand_;
        this->currentCommand_ = Command();
        emit this->commandFinished(command.requestId, response.cmd.isEmpty() ? command.cmd : response.cmd,
                                   response.ok, response.error, response.info, response.params);
        this->sendNext();
    }
    else if (header.type == MessageType::BfData)
    {
        BeamFrame frame;
        if (!parseBfFrame(header, payload, &frame, &error))
        {
            this->abortWithError(error);
            return;
        }
        this->lastBfFrameMs_.store(QDateTime::currentMSecsSinceEpoch());
        this->beamQueue_->push(frame);
        std::shared_ptr<RecordingWriter> recorder;
        {
            std::lock_guard<std::mutex> lock(this->recorderMutex_);
            recorder = this->recorder_;
        }
        if (recorder && recorder->acceptsFrames())
            recorder->enqueue(frame);
    }
    else if (header.type == MessageType::ScanData)
    {
        ScanFrame frame;
        if (!parseScanFrame(header, payload, &frame, &error))
        {
            this->abortWithError(error);
            return;
        }
        this->scanQueue_->push(frame);
        std::shared_ptr<ScanRecordingWriter> scan_recorder;
        {
            std::lock_guard<std::mutex> lock(this->recorderMutex_);
            scan_recorder = this->scanRecorder_;
        }
        if (scan_recorder && scan_recorder->acceptsFrames())
            scan_recorder->enqueue(frame);
    }
    else if (header.type == MessageType::InferenceData)
    {
        InferenceFrame frame;
        if (!parseInferenceFrame(header, payload, &frame, &error))
        {
            this->abortWithError(error);
            return;
        }
        this->inferenceQueue_->push(frame);
    }
    else
    {
        this->abortWithError(QStringLiteral("Received illegal message type"));
    }
}

void beamedge::client::ControlClient::onParserError(const QString &error)
{
    this->abortWithError(error);
}

void beamedge::client::ControlClient::sendNext()
{
    if (this->busy_ || !this->connected_.load() || this->commandQueue_.isEmpty() || this->socket_ == nullptr)
        return;
    this->currentCommand_ = this->commandQueue_.dequeue();
    this->busy_ = true;
    const QByteArray frame = encodeControlRequest(this->currentCommand_.requestId,
                                                   this->currentCommand_.cmd,
                                                   this->currentCommand_.params);
    const qint64 written = this->socket_->write(frame);
    if (written != frame.size())
    {
        this->abortWithError(QStringLiteral("Command send failed"));
        return;
    }
    this->pendingWriteBytes_ += frame.size();
    this->sentBytes_ += static_cast<quint64>(frame.size());
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->start(this->commandTimeoutMs_ <= 0 ? 5000 : this->commandTimeoutMs_);
}

void beamedge::client::ControlClient::finishCurrent(bool ok, int error, const QString &info, const QJsonObject &params)
{
    if (!this->busy_)
        return;
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->stop();
    this->busy_ = false;
    const Command command = this->currentCommand_;
    this->currentCommand_ = Command();
    emit this->commandFinished(command.requestId, command.cmd, ok, error, info, params);
    this->sendNext();
}

void beamedge::client::ControlClient::abortWithError(const QString &error)
{
    this->connected_ = false;
    this->stopHeartbeat();
    if (this->connectTimer_ != nullptr)
        this->connectTimer_->stop();
    if (this->commandTimer_ != nullptr)
        this->commandTimer_->stop();
    if (this->busy_)
        this->finishCurrent(false, -4, error, QJsonObject());
    this->commandQueue_.clear();
    this->currentCommand_ = Command();
    this->busy_ = false;
    if (this->parser_)
        this->parser_->reset();
    if (this->socket_ != nullptr)
        this->socket_->abort();
    this->pendingWriteBytes_.store(0);
    emit this->protocolError(error);
    emit this->connectionChanged(false, error);
}

void beamedge::client::ControlClient::startHeartbeat()
{
    this->heartbeatPending_ = false;
    this->heartbeatRequestId_ = 0;
    this->heartbeatRejectedLogged_ = false;
    if (this->heartbeatTimer_ == nullptr || this->heartbeatIntervalMs_ <= 0)
        return;
    this->heartbeatTimer_->start();
    this->sendHeartbeat();
}

void beamedge::client::ControlClient::stopHeartbeat()
{
    if (this->heartbeatTimer_ != nullptr)
        this->heartbeatTimer_->stop();
    this->heartbeatPending_ = false;
    this->heartbeatRequestId_ = 0;
}

void beamedge::client::ControlClient::sendHeartbeat()
{
    if (!this->connected_.load() || this->socket_ == nullptr ||
        this->heartbeatPending_ || this->heartbeatIntervalMs_ <= 0)
        return;

    quint32 request_id = this->nextRequestId_++;
    if (request_id == 0)
        request_id = this->nextRequestId_++;
    const QByteArray frame = encodeControlRequest(request_id, QStringLiteral("ping"), QJsonObject());
    const qint64 written = this->socket_->write(frame);
    if (written != frame.size())
    {
        this->abortWithError(QStringLiteral("Heartbeat send failed"));
        return;
    }
    this->pendingWriteBytes_ += frame.size();
    this->sentBytes_ += static_cast<quint64>(frame.size());
    this->heartbeatRequestId_ = request_id;
    this->heartbeatPending_ = true;
    this->heartbeatSentClock_.start();
}

void beamedge::client::ControlClient::onHeartbeatTimer()
{
    if (!this->connected_.load())
    {
        this->stopHeartbeat();
        return;
    }
    if (this->heartbeatPending_ && this->heartbeatTimeoutMs_ > 0 &&
        this->heartbeatSentClock_.hasExpired(this->heartbeatTimeoutMs_))
    {
        this->heartbeatPending_ = false;
        this->abortWithError(QStringLiteral("Heartbeat timeout, server not responding"));
        return;
    }
    if (!this->heartbeatPending_)
        this->sendHeartbeat();
}
