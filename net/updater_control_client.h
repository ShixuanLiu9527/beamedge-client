#ifndef BEAMEDGE_CLIENT_UPDATER_CONTROL_CLIENT_H
#define BEAMEDGE_CLIENT_UPDATER_CONTROL_CLIENT_H

#include <memory>
#include <QAbstractSocket>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include "core/frame_protocol.h"

class QTcpSocket;
class QTimer;

namespace beamedge
{
    namespace client
    {
        /**
         * One-shot control request client for the standalone server updater.
         *
         * BeamEdge Server v1.3.0 moves update_prepare, update_cancel and
         * update_status to the updater port (default 8081) and handles one
         * CONTROL_REQUEST per connection. This client opens a fresh connection
         * for each request, sends a CONTROL_REQUEST and waits for the matching
         * CONTROL_RESPONSE.
         */
        class UpdaterControlClient : public QObject
        {
            Q_OBJECT

        public:
            explicit UpdaterControlClient(QObject *parent = nullptr);
            ~UpdaterControlClient() override;

            UpdaterControlClient(const UpdaterControlClient &) = delete;
            UpdaterControlClient &operator=(const UpdaterControlClient &) = delete;

            void request(const QString &host,
                         quint16 port,
                         const QString &cmd,
                         const QJsonObject &params = QJsonObject(),
                         int timeoutMs = 5000);
            void cancel();
            bool isActive() const { return this->active_; }

        signals:
            void finished(bool ok,
                          int error,
                          const QString &cmd,
                          const QString &info,
                          const QJsonObject &params);
            void logMessage(const QString &message);

        private slots:
            void onConnected();
            void onDisconnected();
            void onReadyRead();
            void onSocketError(QAbstractSocket::SocketError error);
            void onTimeout();

        private:
            void onFrame(const FrameHeader &header, const QByteArray &payload);
            void onParserError(const QString &error);
            void finish(bool ok,
                        int error,
                        const QString &info,
                        const QJsonObject &params);

            QTcpSocket *socket_ = nullptr;
            QTimer *timer_ = nullptr;
            std::unique_ptr<FrameParser> parser_;
            QString cmd_;
            QByteArray requestFrame_;
            quint32 requestId_ = 1;
            bool active_ = false;
        };
    }
}

#endif
