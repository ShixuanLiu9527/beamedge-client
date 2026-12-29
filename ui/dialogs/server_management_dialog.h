#ifndef BEAMEDGE_CLIENT_SERVER_MANAGEMENT_DIALOG_H
#define BEAMEDGE_CLIENT_SERVER_MANAGEMENT_DIALOG_H

#include <QWidget>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <QVector>

#include "core/parameter_limits.h"
#include "core/server_release_client.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class QWidget;
class QTimer;

namespace beamedge
{
    namespace client
    {
        class ArrayGeometryWidget;
        class ControlClient;
        class DeviceTabs;
        class UpdateClient;
        class UpdaterControlClient;
        class ToggleSwitch;

        /**
         * Maintenance panel embedded in the left sidebar for BeamEdge server
         * operations:
         *  - server update downloaded from GitHub releases or a local package,
         *    handled by the standalone updater service on the update port
         *    (default 8081)
         *  - RKNN model upload over the control port (default 8080)
         *  - array and FIR configuration read/write on the control port
         *  - microphone health readout on the control port
         */
        class ServerManagementDialog : public QWidget
        {
            Q_OBJECT

        public:
            ServerManagementDialog(ControlClient *client,
                                   const QString &host,
                                   quint16 controlPort,
                                   quint16 updatePort,
                                   const QString &updateToken,
                                   const ServerLimits &limits,
                                   const QString &serverVersion,
                                   QWidget *parent = nullptr);
            ~ServerManagementDialog() override;

            void setCurrentTab(int index);
            void setConnectionTarget(const QString &host,
                                     quint16 controlPort,
                                     quint16 updatePort);
            void setServerVersion(const QString &version);
            void refreshDeviceData();

        signals:
            void logMessage(const QString &message);
            void updateTokenChanged(const QString &token);
            void serverUpdateActiveChanged(bool active);

        private slots:
            void onCommandFinished(quint32 requestId,
                                   const QString &cmd,
                                   bool ok,
                                   int error,
                                   const QString &info,
                                   const QJsonObject &params);
            void onUpdaterControlFinished(bool ok,
                                          int error,
                                          const QString &cmd,
                                          const QString &info,
                                          const QJsonObject &params);
            void onConnectionChanged(bool connected, const QString &detail);
            void onReleasesReady(bool ok,
                                 const QList<ServerReleaseInfo> &releases,
                                 const QString &error);
            void onDownloadProgress(qint64 received, qint64 total);
            void onDownloadReady(bool ok, const QString &path, const QString &error);
            void onVersionChanged(int index);
            void onUpdateProgress(qint64 sentBytes, qint64 totalBytes);
            void onUpdateFinished(bool ok,
                                  const QString &state,
                                  const QString &info,
                                  const QString &error);
            void onUpdatePollTimer();
            void onModelTimer();

            void onRefreshVersions();
            void onBrowseServerPackage();
            void onDownloadUpdate();
            void onInstallUpdate();
            void onCancelServerUpdate();
            void onBrowseModel();
            void onStartModelUpdate();
            void onCancelModelUpdate();
            void onReadArrayConfig();
            void onApplyArrayConfig();
            void onApplyFirConfig();
            void onReadMicHealth();

        private:
            enum class ServerStage
            {
                Idle,
                DownloadingChecksum,
                DownloadingPackage,
                Preparing,
                Uploading,
                Cancelling,
                Applying
            };

            struct PendingUpdaterCommand
            {
                QString cmd;
                QJsonObject params;
                int timeoutMs = 5000;
            };

            struct ArrayInfoField
            {
                QString key;
                QWidget *editor = nullptr;
                QJsonValue original;
            };

            struct ArrayElementRow
            {
                QJsonObject original;
                QVector<QWidget *> editors;
            };

            struct MicChannelRow
            {
                QLabel *channelLabel = nullptr;
                QLabel *meanLabel = nullptr;
                QLabel *stdLabel = nullptr;
                QLabel *stateLabel = nullptr;
            };

            void rebuildArrayEditor();
            QJsonObject buildArrayConfigFromEditor() const;
            void updateMicHealthDisplay(const QJsonObject &params);
            void setMicHealthError(const QString &message);
            void clearPackageSelection();

            void appendLog(const QString &text);
            void updateControls();
            void updateServerStatusLabel();
            void updateTabPageSizing();
            void setServerStage(ServerStage stage);
            void notifyServerUpdateActivity();
            void sendCommand(const QString &cmd, const QJsonObject &params = QJsonObject());
            void sendUpdaterCommand(const QString &cmd,
                                    const QJsonObject &params = QJsonObject(),
                                    int timeoutMs = 5000);
            void sendNextUpdaterCommand();
            QString tokenText() const;
            void fetchServerReleases();
            const ServerReleaseInfo *selectedRelease() const;
            void startReleaseDownload(const ServerReleaseInfo &release);
            void beginServerUpdate();
            void startServerUpload(const QJsonObject &params);
            void finishServerUpdate(bool ok, const QString &message,
                                    const QString &englishMessage = QString());
            void setUpdateProgress(qint64 sent, qint64 total);
            void setDownloadProgress(qint64 received, qint64 total);
            void finishDownloadFailure(const QString &message,
                                       const QString &englishMessage = QString());
            void failModelUpload(const QString &message);

            ControlClient *client_ = nullptr;
            UpdateClient *updateClient_ = nullptr;
            UpdaterControlClient *updaterClient_ = nullptr;
            ServerReleaseClient *releaseClient_ = nullptr;
            QTimer *pollTimer_ = nullptr;
            QTimer *modelTimer_ = nullptr;
            QString host_;
            quint16 controlPort_ = 8080;
            quint16 updatePort_ = 8081;
            QQueue<PendingUpdaterCommand> updaterQueue_;
            bool updaterBusy_ = false;
            bool updaterStatusReceived_ = false;
            QString updateToken_;
            QString persistedToken_;
            ServerLimits limits_;
            QString serverVersion_;

            QLineEdit *tokenEdit_ = nullptr;
            QLabel *serverVersionLabel_ = nullptr;
            DeviceTabs *tabs_ = nullptr;

            // Server update tab
            QComboBox *versionCombo_ = nullptr;
            QPushButton *refreshVersionsButton_ = nullptr;
            QLineEdit *localPackageEdit_ = nullptr;
            QPushButton *browsePackageButton_ = nullptr;
            QProgressBar *downloadProgress_ = nullptr;
            QProgressBar *updateProgress_ = nullptr;
            QLabel *updateStatusLabel_ = nullptr;
            ToggleSwitch *forceUpdateCheck_ = nullptr;
            QPushButton *downloadButton_ = nullptr;
            QPushButton *installUpdateButton_ = nullptr;
            QPushButton *cancelUpdateButton_ = nullptr;
            ServerStage serverStage_ = ServerStage::Idle;
            bool serverUpdateActive_ = false;
            QList<ServerReleaseInfo> serverReleases_;
            QString pendingChecksumPath_;
            QString pendingPackageName_;
            QString pendingSha256_;
            QString packagePath_;
            QString packageVersion_;
            QString packageSha256_;
            qint64 packageSize_ = 0;
            bool packageFromLocal_ = false;
            QString activeToken_;
            QString lastUpdateState_;
            QString serverErrorMessage_;

            // Model update tab
            QLineEdit *modelPathEdit_ = nullptr;
            QProgressBar *modelProgress_ = nullptr;
            QLabel *modelStatusLabel_ = nullptr;
            QPushButton *startModelButton_ = nullptr;
            QPushButton *cancelModelButton_ = nullptr;
            bool modelBusy_ = false;
            bool modelUploading_ = false;
            bool modelWaitingEnd_ = false;
            bool modelAbortPending_ = false;
            QFile modelFile_;
            QString modelPath_;
            QString modelSha256_;
            qint64 modelTotalBytes_ = 0;
            qint64 modelSentBytes_ = 0;
            QString modelToken_;

            // Device config tab
            QScrollArea *arrayScrollArea_ = nullptr;
            ArrayGeometryWidget *arrayGeometryWidget_ = nullptr;
            QJsonObject arrayConfigTemplate_;
            QJsonObject pendingArrayConfig_;
            QVector<ArrayInfoField> arrayInfoFields_;
            QStringList arrayElementKeys_;
            QVector<ArrayElementRow> arrayElementRows_;
            QLabel *arrayStatusLabel_ = nullptr;
            QPushButton *readArrayButton_ = nullptr;
            QPushButton *applyArrayButton_ = nullptr;
            QComboBox *firCombo_ = nullptr;
            QLabel *firStatusLabel_ = nullptr;
            QPushButton *applyFirButton_ = nullptr;

            // Microphone health tab
            int micTabIndex_ = -1;
            QLabel *micHintLabel_ = nullptr;
            QPushButton *readMicButton_ = nullptr;
            QLabel *micStatusLabel_ = nullptr;
            QLabel *micBadChannelsLabel_ = nullptr;
            QLabel *micBlocksLabel_ = nullptr;
            QLabel *micErrorLabel_ = nullptr;
            QVector<MicChannelRow> micChannelRows_;
        };
    }
}

#endif
