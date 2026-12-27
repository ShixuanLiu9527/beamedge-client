#include "net/updater_control_client.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QTcpSocket>
#include <QTimer>

namespace
{
    quint32 NextRequestId(quint32 current)
    {
        quint32 next = current + 1;
        if (next == 0)
            next = 1;
        return next;
    }
}

beamedge::client::UpdaterControlClient::UpdaterControlClient(QObject *parent)
    : QObject(parent)
{
    this->socket_ = new QTcpSocket(this);
    QObject::connect(this->socket_, &QTcpSocket::connected, this, &UpdaterControlClient::onConnected);
    QObject::connect(this->socket_, &QTcpSocket::disconnected, this, &UpdaterControlClient::onDisconnected);
    QObject::connect(this->socket_, &QTcpSocket::readyRead, this, &UpdaterControlClient::onReadyRead);
    QObject::connect(this->socket_, &QAbstractSocket::errorOccurred,
                     this, &UpdaterControlClient::onSocketError);

    this->timer_ = new QTimer(this);
    this->timer_->setSingleShot(true);
    QObject::connect(this->timer_, &QTimer::timeout, this, &UpdaterControlClient::onTimeout);

    this->parser_ = std::make_unique<FrameParser>(
        [this](const FrameHeader &header, const QByteArray &payload)
        { this->onFrame(header, payload); },
        [this](const QString &error)
        { this->onParserError(error); });
}

beamedge::client::UpdaterControlClient::~UpdaterControlClient()
{
    if (this->timer_ != nullptr)
        this->timer_->stop();
    if (this->socket_ != nullptr)
    {
        this->socket_->disconnect(this);
        this->socket_->abort();
    }
}

void beamedge::client::UpdaterControlClient::request(const QString &host,
                                                     quint16 port,
                                                     const QString &cmd,
                                                     const QJsonObject &params,
                                                     int timeoutMs)
{
    if (this->active_)
        this->cancel();
    if (this->timer_ != nullptr)
        this->timer_->stop();
    if (this->socket_ != nullptr)
        this->socket_->abort();
    this->parser_->reset();

    this->cmd_ = cmd;
    this->requestFrame_.clear();
    this->active_ = false;

    const QString clean_host = host.trimmed();
    if (clean_host.isEmpty())
    {
        emit this->finished(false, -2, cmd, QStringLiteral("Updater service address is empty"), QJsonObject());
        return;
    }
    if (port == 0)
    {
        emit this->finished(false, -2, cmd, QStringLiteral("Invalid updater service port"), QJsonObject());
        return;
    }

    this->requestId_ = NextRequestId(this->requestId_);
    this->requestFrame_ = encodeControlRequest(this->requestId_, cmd, params);
    this->active_ = true;
    this->socket_->connectToHost(clean_host, port);
    if (this->timer_ != nullptr)
        this->timer_->start(timeoutMs > 0 ? timeoutMs : 5000);
}

void beamedge::client::UpdaterControlClient::cancel()
{
    if (!this->active_)
        return;
    this->active_ = false;
    if (this->timer_ != nullptr)
        this->timer_->stop();
    if (this->socket_ != nullptr)
        this->socket_->abort();
    this->parser_->reset();
}

void beamedge::client::UpdaterControlClient::onConnected()
{
    if (!this->active_ || this->socket_ == nullptr)
        return;
    const qint64 written = this->socket_->write(this->requestFrame_);
    if (written != this->requestFrame_.size())
    {
        this->finish(false, -3, QStringLiteral("Failed to send updater service request"), QJsonObject());
    }
}

void beamedge::client::UpdaterControlClient::onDisconnected()
{
    if (!this->active_)
        return;
    this->finish(false, -4, QStringLiteral("Updater service connection closed"), QJsonObject());
}

void beamedge::client::UpdaterControlClient::onReadyRead()
{
    if (!this->active_ || this->socket_ == nullptr)
        return;
    const QByteArray data = this->socket_->readAll();
    if (!data.isEmpty())
        this->parser_->append(data);
}

void beamedge::client::UpdaterControlClient::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    if (!this->active_ || this->socket_ == nullptr)
        return;
    this->finish(false, -5, QStringLiteral("Updater service connection error: ") + this->socket_->errorString(),
                 QJsonObject());
}

void beamedge::client::UpdaterControlClient::onTimeout()
{
    if (!this->active_)
        return;
    this->finish(false, -6, QStringLiteral("Timed out waiting for updater service response"), QJsonObject());
}

void beamedge::client::UpdaterControlClient::onParserError(const QString &error)
{
    if (!this->active_)
        return;
    this->finish(false, -7, error, QJsonObject());
}

void beamedge::client::UpdaterControlClient::onFrame(const FrameHeader &header,
                                                     const QByteArray &payload)
{
    if (!this->active_)
        return;
    if (header.type != MessageType::ControlResponse)
    {
        this->finish(false, -8, QStringLiteral("Updater service received unexpected message type"), QJsonObject());
        return;
    }
    ControlResponse response;
    QString error;
    if (!parseControlResponse(header, payload, &response, &error))
    {
        this->finish(false, -8, error, QJsonObject());
        return;
    }
    if (response.requestId != this->requestId_)
    {
        this->finish(false, -8, QStringLiteral("Updater service response ID mismatch"), QJsonObject());
        return;
    }
    this->finish(response.ok, response.error, response.info, response.params);
}

void beamedge::client::UpdaterControlClient::finish(bool ok,
                                                    int error,
                                                    const QString &info,
                                                    const QJsonObject &params)
{
    if (!this->active_)
        return;
    this->active_ = false;
    if (this->timer_ != nullptr)
        this->timer_->stop();
    if (this->socket_ != nullptr)
        this->socket_->abort();
    this->parser_->reset();
    const QString cmd = this->cmd_;
    this->cmd_.clear();
    this->requestFrame_.clear();
    emit this->finished(ok, error, cmd, info, params);
}
