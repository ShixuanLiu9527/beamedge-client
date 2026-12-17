#ifndef BEAMEDGE_CLIENT_SERVER_MANAGEMENT_DIALOG_H
#define BEAMEDGE_CLIENT_SERVER_MANAGEMENT_DIALOG_H

#include <QDialog>
#include <QFile>
#include <QJsonObject>
#include <QString>

#include "core/parameter_limits.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTabWidget;
class QTimer;

namespace beamedge
{
    namespace client
    {
        class ControlClient;
        class UpdateClient;

        /**
         * Maintenance dialog for BeamEdge server operations:
         *  - server package update over TCP 8080 (prepare) + 8081 (upload)
         *  - RKNN model upload over TCP 8080
         *  - array and FIR configuration read/write
         */
        class ServerManagementDialog : public QDialog
        {
            Q_OBJECT

        public:
            ServerManagementDialog(ControlClient *client,
                                   const QString &host,
                                   quint16 controlPort,
                                   const QString &updateToken,
                                   const ServerLimits &limits,
                                   const QString &serverVersion,
                                   QWidget *parent = nullptr);
            ~ServerManagementDialog() override;

        signals:
            void logMessage(const QString &message);

        private slots:
            void onCommandFinished(quint32 requestId,
                                   const QString &cmd,
                                   bool ok,
                                   int error,
                                   const QString &info,
                                   const QJsonObject &params);
            void onConnectionChanged(bool connected, const QString &detail);
            void onUpdateProgress(qint64 sentBytes, qint64 totalBytes);
            void onUpdateFinished(bool ok,
                                  const QString &state,
                                  const QString &info,
                                  const QString &error);
            void onUpdatePollTimer();
            void onModelTimer();

            void onBrowsePackage();
            void onBrowseModel();
            void onStartServerUpdate();
            void onCancelServerUpdate();
            void onQueryUpdateStatus();
            void onStartModelUpdate();
            void onCancelModelUpdate();
            void onReadArrayConfig();
            void onApplyArrayConfig();
            void onApplyScanTaper();
            void onApplyFirConfig();

        private:
            enum class ServerStage
            {
                Idle,
                Preparing,
                Uploading,
                Cancelling,
                Applying
            };

            void appendLog(const QString &text);
            void updateControls();
            void updateServerStatusLabel();
            void sendCommand(const QString &cmd, const QJsonObject &params = QJsonObject());
            QString tokenText() const;
            void startServerUpload(const QJsonObject &params);
            void finishServerUpdate(bool ok, const QString &message);
            void setUpdateProgress(qint64 sent, qint64 total);
            void failModelUpload(const QString &message);
            void loadTaperControls(const QJsonObject &arrayConfig);
            void updateTaperControls();

            ControlClient *client_ = nullptr;
            UpdateClient *updateClient_ = nullptr;
            QTimer *pollTimer_ = nullptr;
            QTimer *modelTimer_ = nullptr;
            QString host_;
            quint16 controlPort_ = 8080;
            QString updateToken_;
            ServerLimits limits_;
            QString serverVersion_;

            QLineEdit *tokenEdit_ = nullptr;
            QLabel *connectionLabel_ = nullptr;
            QLabel *serverVersionLabel_ = nullptr;
            QTabWidget *tabs_ = nullptr;

            // Server update tab
            QLineEdit *packagePathEdit_ = nullptr;
            QLabel *packageShaLabel_ = nullptr;
            QProgressBar *updateProgress_ = nullptr;
            QLabel *updateStatusLabel_ = nullptr;
            QPushButton *startUpdateButton_ = nullptr;
            QPushButton *cancelUpdateButton_ = nullptr;
            QPushButton *queryUpdateButton_ = nullptr;
            ServerStage serverStage_ = ServerStage::Idle;
            QString packagePath_;
            QString packageSha256_;
            qint64 packageSize_ = 0;
            QString activeToken_;
            QString lastUpdateState_;
            QString serverErrorMessage_;

            // Model update tab
            QLineEdit *modelPathEdit_ = nullptr;
            QLabel *modelShaLabel_ = nullptr;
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
            QPlainTextEdit *arrayEdit_ = nullptr;
            QLabel *arrayStatusLabel_ = nullptr;
            QPushButton *readArrayButton_ = nullptr;
            QPushButton *applyArrayButton_ = nullptr;
            QComboBox *scanTaperCombo_ = nullptr;
            QDoubleSpinBox *scanTaperSidelobeSpin_ = nullptr;
            QPushButton *applyTaperButton_ = nullptr;
            QLabel *taperStatusLabel_ = nullptr;
            bool pendingTaperApply_ = false;
            QComboBox *firCombo_ = nullptr;
            QLabel *firStatusLabel_ = nullptr;
            QPushButton *applyFirButton_ = nullptr;

            QPlainTextEdit *logEdit_ = nullptr;
        };
    }
}

#endif
