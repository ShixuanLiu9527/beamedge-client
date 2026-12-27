#ifndef BEAMEDGE_CLIENT_UPDATE_CLIENT_H
#define BEAMEDGE_CLIENT_UPDATE_CLIENT_H

#include <memory>
#include <QAbstractSocket>
#include <QByteArray>
#include <QFile>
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
         * Client for the BeamEdge server package upload protocol on the
         * standalone updater port (default 8081).
         *
         * `update_prepare` must first be sent to the same updater port as a
         * separate CONTROL_REQUEST connection (see UpdaterControlClient); this
         * class then performs UPDATE_HELLO, chunk upload with acknowledgements,
         * UPDATE_FINISH and waits for UPDATE_RESULT.
         */
        class UpdateClient : public QObject
        {
            Q_OBJECT

        public:
            explicit UpdateClient(QObject *parent = nullptr);
            ~UpdateClient() override;

            UpdateClient(const UpdateClient &) = delete;
            UpdateClient &operator=(const UpdateClient &) = delete;

            void start(const QString &host,
                       quint16 port,
                       const QString &token,
                       const QString &packagePath,
                       const QString &sha256,
                       int chunkBytes = 1024 * 1024,
                       int timeoutMs = 30000);
            void cancel();
            bool isActive() const;

        signals:
            void progress(qint64 sentBytes, qint64 totalBytes);
            void finished(bool ok,
                          const QString &state,
                          const QString &info,
                          const QString &error);
            /** Diagnostic log line; requirement: must be English-only, never Chinese. */
            void logMessage(const QString &message);

        private slots:
            void onConnected();
            void onDisconnected();
            void onReadyRead();
            void onSocketError(QAbstractSocket::SocketError error);
            void onTimeout();

        private:
            enum class State
            {
                Idle,
                Connecting,
                WaitReady,
                WaitAck,
                WaitResult,
                Done
            };

            void sendHello();
            void sendNextChunk();
            void sendFinish();
            void onFrame(const FrameHeader &header, const QByteArray &payload);
            void onParserError(const QString &error);
            void fail(const QString &error, const QString &info = QString());
            void succeed(const QString &state, const QString &info);
            void resetSocket();
            void restartTimer();

            QTcpSocket *socket_ = nullptr;
            QTimer *timer_ = nullptr;
            std::unique_ptr<FrameParser> parser_;
            QFile file_;
            State state_ = State::Idle;
            QString host_;
            quint16 port_ = 8081;
            QString token_;
            QString packagePath_;
            QString expectedSha256_;
            qint64 totalBytes_ = 0;
            qint64 sentBytes_ = 0;
            int chunkBytes_ = 1024 * 1024;
            int timeoutMs_ = 30000;
            quint32 nextRequestId_ = 1;
            quint32 pendingRequestId_ = 0;
        };
    }
}

#endif
