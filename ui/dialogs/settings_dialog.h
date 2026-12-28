#ifndef BEAMEDGE_CLIENT_SETTINGS_DIALOG_H
#define BEAMEDGE_CLIENT_SETTINGS_DIALOG_H

#include <QDialog>
#include <QJsonObject>
#include "core/algorithm_values.h"
#include "core/app_config.h"
#include "core/parameter_limits.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class QSpinBox;
class QTabWidget;
class QTimer;

namespace beamedge
{
    namespace client
    {
        class ToggleSwitch;
    }
}

namespace beamedge
{
    namespace client
    {
        class SettingsDialog : public QDialog
        {
            Q_OBJECT

        public:
            explicit SettingsDialog(const AppConfig &config,
                                    const AlgorithmValues &algorithm,
                                    const ServerLimits &limits,
                                    QWidget *parent = nullptr);

            AppConfig config() const { return this->config_; }
            AlgorithmValues algorithmValues() const { return this->algorithmValues_; }
            AlgorithmValues currentAlgorithmValues() const;
            void setCurrentTab(int index);
            void setServerReady(bool ready);
            void setPowerStatus(const QString &mode, bool valid);
            void setPowerModeError(const QString &message);
            void handleStandbyResult(bool ok, int error, const QString &cmd,
                                     const QString &info, const QJsonObject &params);
            bool applyChanges();

        public slots:
            void accept() override;
            void setAlgorithmValues(const AlgorithmValues &values);
            void setAlgorithmStatus(const QString &text);
            void setScanWeighting(const QString &weighting);
            void setScanSettings(int pointsHalf,
                                 double altMinDeg,
                                 const QString &algorithm,
                                 const QString &taper,
                                 const QString &weighting);
            void setCalibrationValues(double sensitivityDb,
                                      bool sensitivityValid,
                                      double gain,
                                      bool gainValid);
            void setHardwareSamplingFrequency(double hardwareFs, double configuredFs);
            void setApplyPending();
            void setApplySuccess();
            void setApplyFailure(const QString &message);

        signals:
            void readAlgorithmRequested();
            void checkAlgorithmRequested();
            void applyRequested();
            void mockConnectRequested();
            void mutualExclusionChanged(bool enabled);
            void powerModeRequested(const QString &mode);
            void standbyStatusRefreshRequested();
            void standbyActionRequested(const QString &cmd);

        protected:
            void showEvent(QShowEvent *event) override;

        private slots:
            void browseRecordingDirectory();
            void markDirty();

        private:
            void setApplyButtonText(const QString &text);
            void refreshStandbyStatus();
            void handleStandbyAction(const QString &cmd);
            void updatePowerModeControls();
            void updateStandbyUi();
            void updateStandbyPollState();
            void fitHeightToCurrentTab();
            AppConfig config_;
            AlgorithmValues algorithmValues_;
            ServerLimits serverLimits_;
            QLineEdit *hostEdit_ = nullptr;
            QSpinBox *portSpin_ = nullptr;
            QSpinBox *updatePortSpin_ = nullptr;
            QSpinBox *connectTimeoutSpin_ = nullptr;
            QSpinBox *commandTimeoutSpin_ = nullptr;
            ToggleSwitch *autoReconnectCheck_ = nullptr;
            QSpinBox *historySpin_ = nullptr;
            QSpinBox *defaultWindowSpin_ = nullptr;
            QSpinBox *beamQueueSpin_ = nullptr;
            QSpinBox *scanPointsSpin_ = nullptr;
            QDoubleSpinBox *scanAltMinSpin_ = nullptr;
            QComboBox *scanTaperCombo_ = nullptr;
            QComboBox *scanWeightingCombo_ = nullptr;
            QLineEdit *sensitivityEdit_ = nullptr;
            QLineEdit *opAmpGainEdit_ = nullptr;
            QDoubleSpinBox *samplingFrequencySpin_ = nullptr;
            QLabel *hardwareFsLabel_ = nullptr;
            QDoubleSpinBox *waveVelocitySpin_ = nullptr;
            QDoubleSpinBox *lowerFrequencySpin_ = nullptr;
            QDoubleSpinBox *upperFrequencySpin_ = nullptr;
            QDoubleSpinBox *snapshotWindowSpin_ = nullptr;
            QDoubleSpinBox *covarianceIndexSpin_ = nullptr;
            QLabel *algorithmStatusLabel_ = nullptr;
            QWidget *algorithmPage_ = nullptr;
            QTabWidget *tabs_ = nullptr;
            int softwareTabIndex_ = -1;
            int performanceTabIndex_ = -1;
            QLineEdit *recordingDirectoryEdit_ = nullptr;
            QComboBox *recordingBitDepthCombo_ = nullptr;
            QComboBox *languageCombo_ = nullptr;
            ToggleSwitch *checkUpdatesCheck_ = nullptr;
            ToggleSwitch *themeSwitch_ = nullptr;
            ToggleSwitch *mutualExclusionSwitch_ = nullptr;
            QComboBox *powerModeCombo_ = nullptr;
            QPushButton *powerApplyButton_ = nullptr;
            QLabel *powerMessageLabel_ = nullptr;
            bool powerModePending_ = false;
            bool powerModeDirty_ = false;
            bool powerStatusValid_ = false;
            bool powerModeApplied_ = false;
            QString powerModeRequested_;
            QString powerServerMode_;
            QString powerAppliedMode_;
            ToggleSwitch *standbySwitch_ = nullptr;
            QLabel *standbyMessageLabel_ = nullptr;
            QTimer *standbyPollTimer_ = nullptr;
            bool standbyRequestInFlight_ = false;
            bool standbyActionPending_ = false;
            QString standbyActionCommand_;
            QString standbyState_;
            QString standbyGpio_;
            QString standbyLastError_;
            QString standbyTransientError_;
            double standbyNextAllowedSec_ = 0.0;
            QLabel *themeValueLabel_ = nullptr;
            QPushButton *applyButton_ = nullptr;
            bool serverReady_ = true;
            bool applying_ = false;
            bool dirtyWhileApplying_ = false;
        };
    }
}

#endif
