#ifndef BEAMEDGE_CLIENT_MAIN_WINDOW_H
#define BEAMEDGE_CLIENT_MAIN_WINDOW_H

#include <memory>
#include <QJsonObject>
#include <QList>
#include <QMainWindow>
#include <QPointer>
#include <QStringList>
#include "core/algorithm_values.h"
#include "core/app_config.h"
#include "core/beam_frame.h"
#include "core/frame_queue.h"
#include "core/parameter_limits.h"
#include "core/waveform_buffer.h"

class QAction;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QProgressDialog;
class QPushButton;
class QSlider;
class QSpinBox;
class QSplitter;
class QTabWidget;
class QThread;
class QTimer;

namespace beamedge
{
    namespace client
    {
        class ControlClient;
        class RecordingWriter;
        class ScanRecordingWriter;
        class ServerManagementDialog;
        class SettingsDialog;
        class UpdateChecker;
        class WaveformWidget;
        class SpectrumWidget;
        class HemisphereWidget;
        class InferenceBarWidget;
        class PlaybackAudioPlayer;
        class ToggleSwitch;
        class UpdaterControlClient;

        class MainWindow : public QMainWindow
        {
            Q_OBJECT

        public:
            explicit MainWindow(const AppConfig &config,
                                bool configCreated,
                                const QString &configError,
                                QWidget *parent = nullptr);
            ~MainWindow() override;

            void connectToServer(const QString &host, quint16 port);
            void openPlayback(const QString &path);
            void openScanPlayback(const QString &path);
            void setTabIndex(int index);

        protected:
            void closeEvent(QCloseEvent *event) override;

        private slots:
            void onDisconnectClicked();
            void onConnectionButtonClicked();
            void onRestartServer();
            void onMockClicked();
            void onBoardConnectClicked();
            void onConnectionChanged(bool connected, const QString &detail);
            void onCommandFinished(quint32 requestId,
                                   const QString &cmd,
                                   bool ok,
                                   int error,
                                   const QString &info,
                                   const QJsonObject &params);
            void onProtocolError(const QString &detail);
            void onDataTimer();
            void onStatusTimer();

            void onApplyAlgorithmFromMain();
            void onApplyBeamformer();
            void onStart();
            void onStop();
            void onRunButtonClicked();
            void onReset();
            void onApplyRedirect();
            void onScanToggleClicked();
            void onScanRecordClicked();
            void onOpenScanPlayback();
            void onExportScanCsv();
            void onScanPlaybackToggle();
            void onScanPlaybackClose();
            void onScanPlaybackTimer();
            void onScanPlaybackSliderMoved(int index);
            void onScanModeChanged(int index);
            void createDeviceManagementPanel();
            void syncDeviceManagementTarget();
            void onRecordClicked();
            void onOpenPlayback();
            void onOpenMediaFile();
            void onExportPlaybackCsv();
            void onExportSpectrumCsv();
            void onExportStftCsv();
            void onExportStftPng();
            void onCheckForUpdates();
            void onShowAbout();
            void onOpenSettings();
            void onPlaybackToggle();
            void onPlaybackClose();
            void onPlaybackTimer();
            void onPlaybackSliderMoved(int ms);
            void onSelectPlaybackRange();
            void onWaveformRangeSelected(qint64 startSample, qint64 endSample);
            void onBeamDirectionPicked(double altDeg, double azDeg);
            void onAutoFollowChanged(bool enabled);
            void onFreezeChanged(bool frozen);
            void onYModeChanged(int index);
            void onYRangeChanged();
            void onYViewChanged(int mode, double minimum, double maximum);
            void onResetView();
            void onWindowSecondsEdited(double seconds);
            void onApplyWindowSeconds();
            void onApplyYAxis();
            void onSpectrumToggled(bool enabled);
            void updateWaveformApplyFeedback();
            void updateSpectrum();
            void applySpectrumSettings();
            void applyStftSettings();
            void updateSpectrumResampleApplyState();
            void updateStftApplyState();
            void updateStftIntervalLimit();
            void setSpectrumPlotExpanded(bool expanded);
            void updateSpectrumExpandButtons();
            void updateSpectrumControls();
            void updateSpectrumZoomButtons();

        private:
            void buildUi();
            void showSettings(int tabIndex);
            void setupNetwork();
            void shutdownNetwork();
            void logMessage(const QString &message);
            void setConnectedUi(bool connected);
            void setConnectingUi(bool connecting);
            bool serverReady() const;
            bool boardOnline() const;
            bool standbyHoldsControl() const;
            void requestConnection(const QString &host, quint16 port, const QString &source);
            bool startConnection(const QString &host, quint16 port, const QString &source,
                                 bool reconnect = false);
            void scheduleReconnect(const QString &reason);
            void attemptReconnect();
            void startBoardMonitor();
            void stopBoardMonitor();
            void pollBoardStatus();
            void updateBoardMonitorTimer();
            void applyStandbyStateUpdate(const QString &newState, bool updaterReachable);
            void refreshConnectionStatusDisplay();
            void updateServiceStatusIndicators();
            void updateDataWatchdog(qint64 now);
            void updateDiskStatus(qint64 now);
            bool hasRecordingDiskSpace(qint64 required_bytes, bool notify);
            void checkForUpdates(bool manual);
            void addRecentRecording(const QString &path);
            void rebuildRecentRecordingsMenu();
            void openRecordingDirectory();
            void openLogDirectory();
            void updateConnectionButtons();
            void applySettingsFromDialog(SettingsDialog &dialog);
            void finishSettingsApply();
            void noteSettingsApplyFailure(const QString &detail);
            void sendChangeScanTaperCommand(const QString &reason);
            void sendEnableScanCommand(const QString &reason);
            void clearData();
            void updateConnectionStatus(const QString &detail);
            void updateConnectSpinner();
            void updateConnectSpinnerState();
            void updateRecordingUi();
            void updateRecordPulse();
            void updateScanControlsUi();
            void updateThreeDView(bool enabled);
            void retranslateDynamicUi();
            void updateBeamformerTooltip();
            void updateRunButton();
            void updateNoBfChannelDisplay();
            QString activeBeamformerKey() const;
            QString activeNoBfChannel() const;
            void updateApplyFeedback();
            void updateHardwareFsUi();
            void updateLeftPanelsForTab(int index);
            void scheduleMutualExclusion(int index);
            void applyMutualExclusionForTab(int index);
            void syncMutualExclusionMemory();
            void updateSaveStatusUi();
            void updateStatusLabels();
            void sendCommand(const QString &cmd, const QJsonObject &params = QJsonObject());
            double currentSampleRateHz() const;
            double liveSampleRateForConfigured(double configuredFs) const;
            QJsonObject algorithmParameters(const AlgorithmValues &values) const;
            bool validateAlgorithmValues(const AlgorithmValues &values, QString *error,
                                         QString *englishError = nullptr) const;
            QJsonObject recordingMetadata(int index) const;
            QString recordingDirectoryPath() const;
            QString numberString(double value) const;
            void applyAlgorithmParameters(const QJsonObject &params);
            AlgorithmValues configAlgorithmValues() const;
            void setConfigAlgorithmValues(const AlgorithmValues &values);
            void applyAlgorithmValuesToUi(const AlgorithmValues &values,
                                          bool updateSettingsDialog);
            bool saveConfigWithErrorLog(const QString &context);
            void applyInferenceMetadata(const QJsonObject &params);
            void applyServerLimits();
            void applyConfig(const AppConfig &config);
            void stopRecording(const QString &reason, bool notify);
            void maybeFinishRecording();
            QJsonObject scanRecordingMetadata(int index) const;
            void updateScanRecordingUi();
            void stopScanRecording(const QString &reason, bool notify);
            void maybeFinishScanRecording();
            bool loadScanPlaybackFile(const QString &path);
            void enterScanPlayback();
            void exitScanPlayback();
            void pauseScanPlayback();
            void updateScanPlaybackUi();
            void showScanPlaybackFrame();
            ScanFrame currentScanFrame() const;
            bool loadPlaybackFile(const QString &path);
            void enterPlayback();
            void exitPlayback();
            void pausePlayback();
            void seekPlayback(qint64 sample);
            void selectPlaybackRange(qint64 startSample, qint64 endSample);
            void clearPlaybackRange();
            void startPlaybackAudio();
            void stopPlaybackAudio();
            double effectivePlaybackVolume() const;
            void updatePlaybackUi();
            void updatePlaybackView();
            void updatePlaybackInfoBar();
            void updateScanPlaybackInfoBar();
            qint64 playbackDurationMs() const;
            QString formatPlaybackTime(qint64 ms) const;

            AppConfig config_;
            ServerLimits serverLimits_;
            AlgorithmValues algorithmValues_;
            AlgorithmValues pendingAlgorithmValues_;
            AlgorithmValues appliedAlgorithmValues_;
            double hardwareSamplingFrequency_ = 0.0;
            double hardwareConfiguredFrequency_ = 0.0;
            double sensitivityAt1kHzDb_ = 0.0;
            double opAmpGain_ = 1.0;
            bool sensitivityValid_ = false;
            bool opAmpGainValid_ = false;
            bool syncServerScanDefaults_ = false;
            bool algorithmSyncAttempted_ = false;
            double scanTaperSidelobeDb_ = 30.0;
            bool applyParametersPending_ = false;
            bool appliedAlgorithmValid_ = false;
            bool applyBeamformerPending_ = false;
            bool appliedBeamformerValid_ = false;
            QString pendingBeamformer_;
            QString appliedBeamformer_;
            QString noBfChannel_ = QStringLiteral("A1");
            QString pendingNoBfChannel_;
            QString appliedNoBfChannel_;
            bool applyRedirectPending_ = false;
            bool appliedRedirectValid_ = false;
            double pendingAltDeg_ = 0.0;
            double pendingAzDeg_ = 0.0;
            double appliedAltDeg_ = 0.0;
            double appliedAzDeg_ = 0.0;
            ControlClient *client_ = nullptr;
            UpdateChecker *updateChecker_ = nullptr;
            QThread *networkThread_ = nullptr;
            std::shared_ptr<RecordingWriter> recorder_;
            std::shared_ptr<ScanRecordingWriter> scanRecorder_;
            std::shared_ptr<FrameQueue<BeamFrame>> beamQueue_;
            std::shared_ptr<FrameQueue<ScanFrame>> scanQueue_;
            std::shared_ptr<FrameQueue<InferenceFrame>> inferenceQueue_;

            WaveformBuffer waveformBuffer_;
            WaveformBuffer playbackBuffer_;
            bool playbackActive_ = false;
            bool playbackPlaying_ = false;
            qint64 playheadSample_ = 0;
            qint64 playbackAnchorSample_ = 0;
            qint64 playbackAnchorMs_ = 0;
            qint64 playbackTotalSamples_ = 0;
            double playbackSampleRateHz_ = 0.0;
            double playbackPreviousWindowSeconds_ = 0.0;
            bool playbackRangeActive_ = false;
            qint64 playbackRangeStart_ = 0;
            qint64 playbackRangeEnd_ = 0;
            bool playbackMuted_ = false;
            int playbackVolumePercent_ = 100;
            double playbackOpAmpGain_ = 1.0;
            double playbackSensitivityDb_ = 0.0;
            PlaybackAudioPlayer *audioPlayer_ = nullptr;
            QString playbackPath_;
            QString playbackBeamformerKey_;
            QString playbackBeamformerChannel_;
            double playbackLowerFrequencyHz_ = 0.0;
            double playbackUpperFrequencyHz_ = 0.0;
            bool playbackBandwidthValid_ = false;
            QVector<ScanFrame> scanPlaybackFrames_;
            QVector<qint64> scanPlaybackTimesMs_;
            int scanPlaybackIndex_ = 0;
            int scanPlaybackIntervalMs_ = 500;
            bool scanPlaybackActive_ = false;
            bool scanPlaybackPlaying_ = false;
            QString scanPlaybackPath_;
            QString scanPlaybackBeamformerKey_;
            QString scanPlaybackBeamformerChannel_;
            double scanPlaybackSampleRateHz_ = 0.0;
            double scanPlaybackLowerFrequencyHz_ = 0.0;
            double scanPlaybackUpperFrequencyHz_ = 0.0;
            bool scanPlaybackBandwidthValid_ = false;
            QString currentHost_;
            quint16 currentPort_ = 0;
            QString connectSource_;
            QStringList recentRecordings_;
            QMenu *recentRecordingsMenu_ = nullptr;
            QAction *recordAction_ = nullptr;
            QAction *scanRecordAction_ = nullptr;
            QAction *spectrumAction_ = nullptr;
            QAction *expandPlotAction_ = nullptr;
            QAction *checkUpdatesAction_ = nullptr;
            bool updateCheckManual_ = false;
            bool connected_ = false;
            bool connecting_ = false;
            bool reconnectAttempting_ = false;
            bool reconnectSuppressed_ = false;
            bool closing_ = false;
            int reconnectAttempt_ = 0;
            qint64 lastBeamFrameMs_ = 0;
            bool dataStalled_ = false;
            qint64 lastDiskCheckMs_ = 0;
            qint64 lastDiskMonitorMs_ = 0;
            int diskWarningLevel_ = 0;
            bool identityConfirmed_ = false;
            QString serverVersion_;
            QString serverProtocol_;
            int settingsPendingAlgorithmAcks_ = 0;
            int settingsPendingScanAcks_ = 0;
            bool settingsApplyActive_ = false;
            bool settingsApplyFailed_ = false;
            QString settingsApplyError_;
            QString powerMode_ = QStringLiteral("performance");
            bool powerStatusValid_ = false;
            bool powerModePreferenceSynced_ = false;
            bool standbyStatusErrorLogged_ = false;
            QString standbyState_;
            bool updaterOnline_ = false;
            bool boardMonitorActive_ = false;
            bool boardMonitorPaused_ = false;
            bool connectionRequested_ = false;
            bool updaterGateRequired_ = true;
            bool updaterGatePending_ = false;
            QString connectionDetail_;
            bool recordingUi_ = false;
            bool recordingFinalizing_ = false;
            bool recordingFinalizeNotify_ = false;
            quint64 recordingFinalizeFrames_ = 0;
            bool deviceRunning_ = false;
            bool runCommandPending_ = false;
            bool inferenceReady_ = false;
            bool scanEnabled_ = false;
            bool faultValid_ = false;
            int faultIdentity_ = -1;
            QString beamformerName_;
            QString recordingBeamformer_;
            QString recordingBeamformerChannel_;
            QString scanRecordingBeamformer_;
            QString scanRecordingBeamformerChannel_;
            QString taskId_;
            int nextRecordingIndex_ = 1;
            QString currentRecordingPath_;
            QString lastRecordingPath_;
            QString recordingFinalizePath_;
            bool scanRecordingUi_ = false;
            bool scanRecordingFinalizing_ = false;
            bool scanRecordingFinalizeNotify_ = false;
            quint64 scanRecordingFinalizeFrames_ = 0;
            QString scanRecordingFinalizePath_;
            int nextScanRecordingIndex_ = 1;
            QString scanCurrentRecordingPath_;
            QString scanLastRecordingPath_;
            qint64 scanRecordingStartedMs_ = 0;
            qint64 recordingStartedMs_ = 0;
            qint64 lastBeamSequence_ = -1;
            qint64 lastScanSequence_ = -1;
            quint64 sequenceDropped_ = 0;
            int framesSinceStatus_ = 0;
            qint64 statusWindowStartMs_ = 0;
            ScanFrame latestScan_;
            bool hasScan_ = false;
            InferenceFrame latestInference_;
            bool hasInference_ = false;
            qint64 lastInferenceSequence_ = -1;
            int inferenceTensorLength_ = 0;
            int lastInferenceWarnLength_ = -1;

            QTimer *dataTimer_ = nullptr;
            QTimer *statusTimer_ = nullptr;
            QTimer *reconnectTimer_ = nullptr;
            QTimer *boardMonitorTimer_ = nullptr;
            QTimer *recordPulseTimer_ = nullptr;
            QTimer *connectSpinnerTimer_ = nullptr;
            int connectSpinnerAngle_ = 0;
            QTimer *playbackTimer_ = nullptr;
            QTimer *scanPlaybackTimer_ = nullptr;
            QTimer *mutualExclusionTimer_ = nullptr;
            UpdaterControlClient *standbyClient_ = nullptr;
            int mutualExclusionStableTab_ = -1;
            bool mutualExclusionBfOn_ = false;
            bool mutualExclusionScanOn_ = false;
            bool mutualExclusionMemoryInitialized_ = false;

            QPushButton *restartServerButton_ = nullptr;
            bool restartServerPending_ = false;
            QPushButton *boardButton_ = nullptr;
            QLabel *updaterStatusIcon_ = nullptr;
            QLabel *updaterStatusLabel_ = nullptr;
            QLabel *mainServerStatusIcon_ = nullptr;
            QLabel *mainServerStatusLabel_ = nullptr;
            QLabel *connectionLabel_ = nullptr;
            QLabel *serverInfoLabel_ = nullptr;

            QDoubleSpinBox *fsSpin_ = nullptr;
            QLabel *fsActualLabel_ = nullptr;
            QPushButton *moreAlgorithmButton_ = nullptr;
            QPushButton *applyParametersButton_ = nullptr;

            QComboBox *beamformerCombo_ = nullptr;
            QPushButton *applyBeamformerButton_ = nullptr;
            QPushButton *startButton_ = nullptr;
            QPushButton *resetButton_ = nullptr;
            QDoubleSpinBox *altSpin_ = nullptr;
            QDoubleSpinBox *azSpin_ = nullptr;
            QPushButton *applyRedirectButton_ = nullptr;

            ToggleSwitch *scanToggleButton_ = nullptr;
            QLabel *scanToggleLabel_ = nullptr;
            bool scanTogglePending_ = false;
            bool scanToggleDesired_ = false;
            QLabel *scanStatusLabel_ = nullptr;
            QLabel *scanRateLabel_ = nullptr;
            quint64 lastScanFrames_ = 0;
            QPushButton *scanRecordButton_ = nullptr;
            QPushButton *scanOpenPlaybackButton_ = nullptr;
            QPushButton *scanExportCsvButton_ = nullptr;

            QPushButton *recordButton_ = nullptr;
            QPushButton *openPlaybackButton_ = nullptr;
            QPointer<SettingsDialog> settingsDialog_;

            QLabel *runningLabel_ = nullptr;
            QLabel *inferenceLabel_ = nullptr;
            QLabel *faultLabel_ = nullptr;
            QLabel *protocolLabel_ = nullptr;
            QLabel *diskStatusLabel_ = nullptr;
            QLabel *dataStatusLabel_ = nullptr;
            QLabel *saveStatusLabel_ = nullptr;

            ToggleSwitch *autoFollowCheck_ = nullptr;
            QCheckBox *freezeCheck_ = nullptr;
            QDoubleSpinBox *windowSecondsSpin_ = nullptr;
            QPushButton *windowApplyButton_ = nullptr;
            QPushButton *yApplyButton_ = nullptr;
            QPushButton *waveformCursorsButton_ = nullptr;
            QPushButton *spectrumToggleButton_ = nullptr;
            QComboBox *spectrumWindowCombo_ = nullptr;
            QComboBox *spectrumScaleCombo_ = nullptr;
            QPushButton *spectrumCursorsButton_ = nullptr;
            QPushButton *spectrumExpandButton_ = nullptr;
            QPushButton *stftExpandButton_ = nullptr;
            bool spectrumPlotExpanded_ = false;
            QList<int> savedPlotSplitterSizes_;
            QPushButton *spectrumFreqMenuButton_ = nullptr;
            QPushButton *spectrumResampleMenuButton_ = nullptr;
            QDoubleSpinBox *spectrumFreqMinSpin_ = nullptr;
            QDoubleSpinBox *spectrumFreqMaxSpin_ = nullptr;
            QPushButton *spectrumFreqApplyButton_ = nullptr;
            QWidget *spectrumPlaybackControls_ = nullptr;
            QWidget *spectrumZoomControls_ = nullptr;
            QPushButton *spectrumZoomOutButton_ = nullptr;
            QPushButton *spectrumResetZoomButton_ = nullptr;
            QPushButton *spectrumResampleButton_ = nullptr;
            QDoubleSpinBox *spectrumResampleSpin_ = nullptr;
            QPushButton *spectrumResampleApplyButton_ = nullptr;
            QTabWidget *spectrumTabs_ = nullptr;
            SpectrumWidget *stftWidget_ = nullptr;
            QComboBox *stftWindowCombo_ = nullptr;
            QComboBox *stftPowerCombo_ = nullptr;
            QComboBox *stftOverlapCombo_ = nullptr;
            QPushButton *stftFreqMenuButton_ = nullptr;
            QPushButton *stftIntervalMenuButton_ = nullptr;
            QPushButton *stftCursorsButton_ = nullptr;
            QLabel *stftIntervalLabel_ = nullptr;
            QSpinBox *stftIntervalSpin_ = nullptr;
            QPushButton *stftApplyButton_ = nullptr;
            QDoubleSpinBox *stftFreqMinSpin_ = nullptr;
            QDoubleSpinBox *stftFreqMaxSpin_ = nullptr;
            QPushButton *stftFreqApplyButton_ = nullptr;
            bool stftSettingsDirty_ = false;
            double spectrumResampleRateHz_ = 0.0;
            double playbackSpectrumMaxHz_ = 0.0;
            double appliedWindowSeconds_ = 0.0;
            bool windowApplyValid_ = false;
            int appliedYMode_ = 3;
            double appliedYMin_ = -1.0;
            double appliedYMax_ = 1.0;
            double appliedYZero_ = 1.0;
            bool yApplyValid_ = false;
            qint64 lastSpectrumUpdateMs_ = 0;
            QComboBox *yModeCombo_ = nullptr;
            QWidget *yFixedRangePanel_ = nullptr;
            QWidget *yZeroRangePanel_ = nullptr;
            QDoubleSpinBox *yMinSpin_ = nullptr;
            QDoubleSpinBox *yMaxSpin_ = nullptr;
            QDoubleSpinBox *yZeroRangeSpin_ = nullptr;
            QWidget *playbackBar_ = nullptr;
            QPushButton *playbackToggleButton_ = nullptr;
            QPushButton *playbackMuteButton_ = nullptr;
            QSlider *playbackVolumeSlider_ = nullptr;
            QPushButton *playbackRangeButton_ = nullptr;
            QPushButton *playbackZoomInButton_ = nullptr;
            QPushButton *playbackZoomOutButton_ = nullptr;
            QPushButton *playbackPanLeftButton_ = nullptr;
            QPushButton *playbackPanRightButton_ = nullptr;
            QPushButton *playbackCloseButton_ = nullptr;
            QPushButton *playbackExportButton_ = nullptr;
            QWidget *beamControlPanel_ = nullptr;
            QWidget *scanControlPanel_ = nullptr;
            QWidget *deviceManagementHost_ = nullptr;
            ServerManagementDialog *deviceManagementPanel_ = nullptr;
            QWidget *playbackInfoBar_ = nullptr;
            QLabel *playbackFileLabel_ = nullptr;
            QLabel *playbackBeamformerLabel_ = nullptr;
            QLabel *playbackSampleRateLabel_ = nullptr;
            QLabel *playbackBandwidthLabel_ = nullptr;
            QSlider *playbackSlider_ = nullptr;
            QLabel *playbackTimeLabel_ = nullptr;
            QComboBox *scanModeCombo_ = nullptr;
            QPushButton *threeDButton_ = nullptr;
            QPushButton *rawDataButton_ = nullptr;
            QPushButton *inferenceToggleButton_ = nullptr;
            QWidget *inferenceCard_ = nullptr;
            QLabel *scanHintLabel_ = nullptr;
            QWidget *scanPlaybackBar_ = nullptr;
            QPushButton *scanPlaybackToggleButton_ = nullptr;
            QPushButton *scanPlaybackCloseButton_ = nullptr;
            QWidget *scanPlaybackInfoBar_ = nullptr;
            QLabel *scanPlaybackFileLabel_ = nullptr;
            QLabel *scanPlaybackBeamformerLabel_ = nullptr;
            QLabel *scanPlaybackSampleRateLabel_ = nullptr;
            QLabel *scanPlaybackBandwidthLabel_ = nullptr;
            QSlider *scanPlaybackSlider_ = nullptr;
            QLabel *scanPlaybackTimeLabel_ = nullptr;
            WaveformWidget *waveformWidget_ = nullptr;
            SpectrumWidget *spectrumWidget_ = nullptr;
            QWidget *spectrumCard_ = nullptr;
            QSplitter *wavePlotSplitter_ = nullptr;
            HemisphereWidget *hemisphereWidget_ = nullptr;
            InferenceBarWidget *inferenceBarWidget_ = nullptr;
            QPlainTextEdit *logView_ = nullptr;
            QTabWidget *tabs_ = nullptr;
        };
    }
}

#endif
